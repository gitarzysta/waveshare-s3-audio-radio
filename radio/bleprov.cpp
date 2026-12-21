#include "bleprov.h"

#ifdef RADIO_IDF_BUILD
#include <esp_wifi.h>
// Menedżer konfiguracji przez Bluetooth przed połączeniem sam przełącza sterownik Wi-Fi na zapis sieci
// we flashu (WIFI_STORAGE_FLASH), a radio trzyma sieci na własnej liście i tej kopii (NVS nvs.net80211,
// hasło jawnie) nie czyta. Dlatego każde wywołanie esp_wifi_set_storage() trafia tu (linker --wrap,
// idf/main/CMakeLists.txt) i ustawia RAM.
extern "C" esp_err_t __real_esp_wifi_set_storage(wifi_storage_t storage);
extern "C" esp_err_t __wrap_esp_wifi_set_storage(wifi_storage_t) { return __real_esp_wifi_set_storage(WIFI_STORAGE_RAM); }
#endif

#if defined(RADIO_IDF_BUILD) && defined(CONFIG_BT_NIMBLE_ENABLED) && defined(CONFIG_NETWORK_PROV_NETWORK_TYPE_WIFI)

#include <Preferences.h>
#include <WiFi.h>
#include <network_provisioning/manager.h>
#include <protocomm_ble.h>
#include <network_provisioning/scheme_ble.h>
#include <esp_bt.h>
#include <esp_heap_caps.h>
#include <esp_wifi.h>

#include "wifinet.h"

// Rdzeń Arduino przy starcie oddaje do sterty pamięć Bluetooth, jeśli żadna jego biblioteka BLE nie
// jest używana (bleInUse() = false), a kontroler pisałby potem po stercie. Pamięć oddaje release().
extern "C" bool bleInUse(void) { return true; }

namespace bleprov {
namespace {

constexpr uint8_t SAY_ADDRESS_STARTS = 2;  // najwyżej tyle startów z adresem po konfiguracji

enum class State : uint8_t { Off, Waiting, Joining, Joined, Failed };
volatile State state = State::Off;
volatile bool connected = false;  // telefon połączony przez Bluetooth
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
char ssid[33], pass[65];          // sieć z aplikacji, do zapisu po udanym połączeniu
uint32_t joinedMs = 0;

void onEvent(void*, esp_event_base_t base, int32_t id, void* data) {
  if (base == PROTOCOMM_TRANSPORT_BLE_EVENT) {
    if (id == PROTOCOMM_TRANSPORT_BLE_CONNECTED) connected = true;
    else if (id == PROTOCOMM_TRANSPORT_BLE_DISCONNECTED) connected = false;
    return;
  }
  if (base != NETWORK_PROV_EVENT) return;
  switch (id) {
    case NETWORK_PROV_WIFI_CRED_RECV: {
      const wifi_sta_config_t* c = (const wifi_sta_config_t*)data;
      portENTER_CRITICAL(&lock);
      strlcpy(ssid, (const char*)c->ssid, sizeof ssid);
      strlcpy(pass, (const char*)c->password, sizeof pass);
      portEXIT_CRITICAL(&lock);
      state = State::Joining;
      break;
    }
    case NETWORK_PROV_WIFI_CRED_SUCCESS:
      state = State::Joined;
      break;
    case NETWORK_PROV_WIFI_CRED_FAIL:
      state = State::Failed;
      network_prov_mgr_reset_wifi_sm_state_on_failure();  // aplikacja może spróbować jeszcze raz
      break;
    default:
      break;
  }
}

}  // namespace

bool available() { return true; }

void release() {
  // Bez tego RAM kontrolera Bluetooth (także obszar zarezerwowany dla jego kodu w ROM) zostaje
  // odłożony na zapas; tryb konfiguracji wybiera się tylko przy starcie, więc do restartu nie wróci.
  size_t before = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  esp_err_t err = esp_bt_mem_release(ESP_BT_MODE_BTDM);
  Serial.printf("Bluetooth: pamięć oddana (%s), +%u B wewnętrznej\n", esp_err_to_name(err),
                (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) - before));
}

void start(const String& name) {
  // Schemat BLE z hotspotem: domyślny przełącza Wi-Fi w sam tryb STA, co wyłączyłoby hotspot.
  static network_prov_scheme_t scheme = network_prov_scheme_ble;
  scheme.wifi_mode = WIFI_MODE_APSTA;
  network_prov_mgr_config_t cfg = {};
  cfg.scheme = scheme;
  cfg.scheme_event_handler = NETWORK_PROV_SCHEME_BLE_EVENT_HANDLER_FREE_BTDM;  // po końcu: pamięć Bluetooth wraca
  esp_event_handler_register(NETWORK_PROV_EVENT, ESP_EVENT_ANY_ID, onEvent, nullptr);
  esp_event_handler_register(PROTOCOMM_TRANSPORT_BLE_EVENT, ESP_EVENT_ANY_ID, onEvent, nullptr);
  if (network_prov_mgr_init(cfg) != ESP_OK) {
    Serial.println("Bluetooth: nie udało się uruchomić konfiguracji");
    return;
  }
  // Nazwa z przedrostkiem PROV_, bo aplikacja domyślnie pokazuje tylko takie urządzenia (do 29 znaków).
  String service = String("PROV_") + name;
  if (service.length() > 29) service = service.substring(0, 29);
  // Bezpieczeństwo 1 bez kodu (PoP): wymiana kluczy x25519 i szyfrowanie AES-CTR chronią hasło przed
  // podsłuchem. Tak samo jak hotspot (otwarty) nie chroni to przed kimś, kto w tym czasie połączy się
  // z radiem pierwszy.
  if (network_prov_mgr_start_provisioning(NETWORK_PROV_SECURITY_1, nullptr, service.c_str(), nullptr) != ESP_OK) {
    Serial.println("Bluetooth: nie udało się uruchomić konfiguracji");
    network_prov_mgr_deinit();
    return;
  }
  // Menedżer przy starcie przełącza Wi-Fi w sam tryb STA, co wyłącza hotspot: przywracamy AP+STA
  // (konfiguracja hotspotu zostaje w sterowniku, więc wraca z tą samą nazwą i adresem).
  esp_wifi_set_mode(WIFI_MODE_APSTA);
  state = State::Waiting;
  Serial.printf("Bluetooth: konfiguracja Wi-Fi jako \"%s\" (aplikacja ESP BLE Provisioning)\n", service.c_str());
}

bool tick() {
  bool joinedNow = false;
  if (state == State::Joined && joinedMs == 0) {
    char s[33], p[65];
    portENTER_CRITICAL(&lock);
    memcpy(s, ssid, sizeof s);
    memcpy(p, pass, sizeof p);
    portEXIT_CRITICAL(&lock);
    String err;
    if (wifinet::remember(s, p, false, err)) Serial.printf("Bluetooth: zapisano sieć \"%s\"\n", s);
    else Serial.printf("Bluetooth: nie zapisano sieci \"%s\": %s\n", s, err.c_str());
    memset(p, 0, sizeof p);
    portENTER_CRITICAL(&lock);
    memset(pass, 0, sizeof pass);
    portEXIT_CRITICAL(&lock);
    joinedMs = millis();
    joinedNow = true;
  }
  // Kilka sekund, żeby aplikacja odczytała „połączono”, a radio powiedziało adres, potem restart:
  // radio wstaje w nowej sieci (DHCP daje mu zwykle ten sam adres, bo MAC się nie zmienia).
  if (joinedMs && millis() - joinedMs > 8000) {
    Serial.println("Bluetooth: sieć ustawiona, restart");
    Preferences p;
    p.begin("radio", false);
    p.putUChar("sayIp", SAY_ADDRESS_STARTS);  // przy następnych startach adres, aż ktoś otworzy stronę
    p.end();
    ESP.restart();
  }
  return joinedNow;
}

bool active() { return connected || state == State::Joining || state == State::Joined; }

bool takeSayAddress() {
  Preferences p;
  p.begin("radio", false);
  uint8_t left = p.isKey("sayIp") ? p.getUChar("sayIp", 0) : 0;
  if (left > 1) p.putUChar("sayIp", left - 1);
  else if (p.isKey("sayIp")) p.remove("sayIp");
  p.end();
  return left > 0;
}

void addressSeen() {
  Preferences p;
  p.begin("radio", false);
  if (p.isKey("sayIp")) {
    p.remove("sayIp");
    Serial.println("Adres: strona otwarta, radio przestaje mówić adres przy starcie");
  }
  p.end();
}

}  // namespace bleprov

#else

namespace bleprov {
void start(const String&) {}
void release() {}
bool tick() { return false; }
bool active() { return false; }
bool available() { return false; }
bool takeSayAddress() { return false; }
void addressSeen() {}
}  // namespace bleprov

#endif
