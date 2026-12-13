#include "timezone.h"

#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <time.h>

#include "timezones.h"

namespace tz {
namespace {

// Odpowiedź to sama nazwa strefy w jednym wierszu. Darmowe dla użytku niekomercyjnego, bez klucza,
// limit 45 zapytań na minutę z jednego adresu; radio pyta raz po starcie.
constexpr const char* DETECT_URL = "http://ip-api.com/line/?fields=timezone";
constexpr uint32_t DETECT_DELAY_MS = 5000;           // po połączeniu: najpierw strumień i NTP
constexpr uint32_t DETECT_RETRY_MS = 10 * 60 * 1000;  // po nieudanej próbie
constexpr uint8_t DETECT_TRIES = 3;

String zoneName;
String zoneRule;
bool autoOn = false;

volatile Detect detectState = Detect::Idle;
char detected[48];         // nazwa z usługi, zapisuje zadanie wykrywania
String detectedName;       // ostatnia rozpoznana nazwa (do pokazania na stronie)
String detectError;
uint32_t onlineSinceMs = 0, lastTryMs = 0;
uint8_t tries = 0;
bool detectedOnce = false;  // w tym uruchomieniu już się udało

// Reguła POSIX dla nazwy z tabeli; stara nazwa prowadzi do obecnej (canonical = jej nazwa).
bool lookup(const String& name, String& rule, String& canonical) {
  if (name.isEmpty() || name.length() >= 48) return false;
  String want = name;
  for (int hop = 0; hop < 2; hop++) {
    const char* p = TIMEZONES;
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
  p.putBool("auto", autoOn);
  p.end();
}

void runDetect() {
  HTTPClient http;
  WiFiClient client;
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
  autoOn = p.getBool("auto", false);  // wykrywanie włącza użytkownik w karcie „Strefa czasowa”
  p.end();
  if (!lookup(saved, zoneRule, zoneName)) lookup(DEFAULT_NAME, zoneRule, zoneName);
  apply();
  Serial.printf("Strefa czasowa: %s (%s)%s\n", zoneName.c_str(), zoneRule.c_str(), autoOn ? ", automatycznie" : "");
}

bool startDetect() {
  if (detectState == Detect::Running) return true;
  detectState = Detect::Running;
  lastTryMs = millis();
  tries++;
  // Rdzeń 0, jak pobieranie aktualizacji: zadanie audio i loop() są na rdzeniu 1.
  if (xTaskCreatePinnedToCore(detectTask, "tzDetect", 6144, nullptr, 1, nullptr, 0) != pdPASS) {
    detectState = Detect::Failed;
    strlcpy(detected, "out of memory", sizeof(detected));
    return false;
  }
  return true;
}

void tick(bool online) {
  if (!online) {
    onlineSinceMs = 0;
  } else if (!onlineSinceMs) {
    onlineSinceMs = millis();
  }
  if (detectState == Detect::Done) {
    detectState = Detect::Idle;
    String rule, canonical;
    if (lookup(detected, rule, canonical)) {
      detectedOnce = true;
      detectedName = canonical;
      detectError = "";
      if (autoOn && canonical != zoneName) {
        Serial.printf("Strefa czasowa z lokalizacji: %s (było %s)\n", canonical.c_str(), zoneName.c_str());
        zoneName = canonical;
        zoneRule = rule;
        apply();
        save();
      }
    } else {
      detectError = String("unknown zone: ") + detected;
    }
  } else if (detectState == Detect::Failed) {
    detectState = Detect::Idle;
    detectError = detected;
    Serial.printf("Wykrywanie strefy czasowej nie wyszło: %s\n", detected);
  }
  if (autoOn && !detectedOnce && onlineSinceMs && detectState == Detect::Idle && tries < DETECT_TRIES &&
      millis() - onlineSinceMs > DETECT_DELAY_MS && (!tries || millis() - lastTryMs > DETECT_RETRY_MS))
    startDetect();
}

const String& name() { return zoneName; }
const char* posix() { return zoneRule.c_str(); }
bool autoDetect() { return autoOn; }

bool set(const String& name, bool on, String& error) {
  String rule, canonical;
  if (!lookup(name, rule, canonical)) {
    error = "unknown time zone";
    return false;
  }
  bool wasAuto = autoOn;
  zoneName = canonical;
  zoneRule = rule;
  autoOn = on;
  apply();
  save();
  if (on && !wasAuto) {
    detectedOnce = false;
    tries = 0;
    if (onlineSinceMs) startDetect();
  }
  return true;
}

String json() {
  static const char* STATES[] = {"idle", "running", "done", "failed"};
  Detect d = detectState;
  return String("{\"name\":\"") + zoneName + "\",\"posix\":\"" + zoneRule + "\",\"auto\":" + (autoOn ? "true" : "false") +
         ",\"detect\":\"" + STATES[(int)d] + "\",\"detected\":\"" + detectedName + "\",\"error\":\"" + detectError + "\"}";
}

const char* table() { return TIMEZONES; }

}  // namespace tz
