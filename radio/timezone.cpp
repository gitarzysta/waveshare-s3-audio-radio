#include "timezone.h"

#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <time.h>

#include "web_gz.h"  // TIMEZONES spakowane z timezones.h (python tools/gen_web_gz.py)

namespace tz {
namespace {

// Odpowiedź to sama nazwa strefy w jednym wierszu. Darmowe dla użytku niekomercyjnego, bez klucza,
// limit 45 zapytań na minutę z jednego adresu; radio pyta tylko na żądanie ze strony.
constexpr const char* DETECT_URL = "http://ip-api.com/line/?fields=timezone";

String zoneName;
String zoneRule;

volatile Detect detectState = Detect::Idle;
char detected[48];         // nazwa z usługi, zapisuje zadanie wykrywania
String detectedName;       // ostatnia rozpoznana nazwa: propozycja dla strony, niczego nie zapisuje
String detectError;

// Tabela rozpakowana przy pierwszym użyciu i trzymana w PSRAM (ok. 13 KB).
const char* zones() {
  static char* table = webgz::inflate(TIMEZONES);
  return table ? table : "";
}

// Reguła POSIX dla nazwy z tabeli; stara nazwa prowadzi do obecnej (canonical = jej nazwa).
bool lookup(const String& name, String& rule, String& canonical) {
  if (name.isEmpty() || name.length() >= 48) return false;
  String want = name;
  for (int hop = 0; hop < 2; hop++) {
    const char* p = zones();
    while (*p) {
      const char* tab = strchr(p, '\t');
      const char* end = strchr(p, '\n');
      if (!tab || !end) return false;
      if ((size_t)(tab - p) == want.length() && strncmp(p, want.c_str(), tab - p) == 0) {
        String value(tab + 1, end - tab - 1);
        if (value[0] != '=') {
          rule = value;
          canonical = want;
          return true;
        }
        want = value.substring(1);
        break;
      }
      p = end + 1;
    }
    if (!*p) return false;
  }
  return false;
}

void apply() {
  setenv("TZ", zoneRule.c_str(), 1);
  tzset();
}

void save() {
  Preferences p;
  p.begin("tz", false);
  p.putString("name", zoneName);
  p.remove("auto");  // klucz dawnego trybu automatycznego
  p.end();
}

void runDetect() {
  WiFiClient client;  // przed HTTPClient: jego destruktor woła stop() na kliencie, więc klient musi żyć dłużej
  HTTPClient http;
  http.setReuse(false);  // po end() nie zostaje otwarte połączenie z ip-api
  http.setConnectTimeout(5000);
  http.setTimeout(5000);
  String body;
  int code = -1;
  if (http.begin(client, DETECT_URL)) {
    code = http.GET();
    if (code == HTTP_CODE_OK) body = http.getString();
    http.end();
  }
  body.trim();
  bool valid = !body.isEmpty() && body.length() < sizeof(detected);
  for (char c : body) valid = valid && (isalnum((unsigned char)c) || strchr("/_+-", c));
  if (code == HTTP_CODE_OK && valid) {
    strlcpy(detected, body.c_str(), sizeof(detected));
    detectState = Detect::Done;
  } else {
    snprintf(detected, sizeof(detected), code == HTTP_CODE_OK ? "bad response" : "HTTP %d", code);
    detectState = Detect::Failed;
  }
}

// vTaskDelete() nie wraca, więc obiekty lokalne zadania (HTTPClient, NetworkClientSecure, String)
// nigdy by się nie zwolniły: każde uruchomienie gubiło kilka KB sterty. Dlatego praca jest
// w osobnej funkcji, a zadanie tylko ją woła.
void detectTask(void*) {
  runDetect();
  vTaskDelete(nullptr);
}

}  // namespace

void begin() {
  Preferences p;
  p.begin("tz", true);
  String saved = p.getString("name", DEFAULT_NAME);
  p.end();
  if (!lookup(saved, zoneRule, zoneName)) lookup(DEFAULT_NAME, zoneRule, zoneName);
  apply();
  Serial.printf("Strefa czasowa: %s (%s)\n", zoneName.c_str(), zoneRule.c_str());
}

bool startDetect() {
  if (detectState == Detect::Running) return true;
  detectState = Detect::Running;
  detectedName = "";
  detectError = "";
  // Rdzeń 0, jak pobieranie aktualizacji: zadanie audio i loop() są na rdzeniu 1.
  if (xTaskCreatePinnedToCore(detectTask, "tzDetect", 6144, nullptr, 1, nullptr, 0) != pdPASS) {
    detectState = Detect::Failed;
    strlcpy(detected, "out of memory", sizeof(detected));
    return false;
  }
  return true;
}

// Odbiera wynik zadania wykrywania. Wynik jest tylko propozycją: strefę zapisuje dopiero set().
void tick() {
  if (detectState == Detect::Done) {
    detectState = Detect::Idle;
    String rule, canonical;
    if (lookup(detected, rule, canonical)) {
      detectedName = canonical;
      Serial.printf("Strefa czasowa z lokalizacji: %s (zapisana %s)\n", canonical.c_str(), zoneName.c_str());
    } else {
      detectError = String("unknown zone: ") + detected;
    }
  } else if (detectState == Detect::Failed) {
    detectState = Detect::Idle;
    detectError = detected;
    Serial.printf("Wykrywanie strefy czasowej nie wyszło: %s\n", detected);
  }
}

const String& name() { return zoneName; }
const char* posix() { return zoneRule.c_str(); }

bool set(const String& name, String& error) {
  String rule, canonical;
  if (!lookup(name, rule, canonical)) {
    error = "unknown time zone";
    return false;
  }
  zoneName = canonical;
  zoneRule = rule;
  apply();
  save();
  return true;
}

String json() {
  tick();  // strona nie zobaczy stanu „gotowe” bez wyniku
  return String("{\"name\":\"") + zoneName + "\",\"posix\":\"" + zoneRule + "\",\"detect\":\"" +
         (detectState == Detect::Running ? "running" : "idle") + "\",\"detected\":\"" + detectedName +
         "\",\"detectError\":\"" + detectError + "\"}";
}

const webgz::Asset& table() { return TIMEZONES; }

}  // namespace tz
