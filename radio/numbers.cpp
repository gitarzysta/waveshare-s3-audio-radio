#include "numbers.h"

#include <FFat.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <Preferences.h>
#include <SHA2Builder.h>
#include <vector>

#include "ota.h"              // REPO_URL, wspólny adres repozytorium
#include "rtclock.h"
#include "station_numbers.h"  // wkompilowany komplet (tylko ta jednostka kompilacji)

String jsonEscape(const String& s);  // radio.ino

namespace numbers {
namespace {

constexpr size_t MAX_PACK = 1024 * 1024;  // 40 nagrań ≈ 270 KB; zapas na dłuższe języki
constexpr int MAX_CLIPS = 64;

// Aktywny język: kod, długości nagrań w RAM (czyta zadanie audio przez clipMs/clipPath).
char activeLang[8] = "";
int activeCount = 0;
uint16_t activeMs[MAX_CLIPS];
uint16_t activeZeroMs = 0;  // długość nagrania „zero” (0.mp3), 0 = aktywny język go nie ma
bool isReady = false;

// Lista języków z numbers.tsv (pisze zadanie w tle, gdy state() == Checking; strona czyta poza tym).
struct Lang {
  String code, sha, url;
  size_t size = 0;
};
std::vector<Lang> list;

volatile State st = State::Idle;
String error;        // pisze zadanie w tle, gdy busy(); strona czyta poza tym
bool waitForAudio = false;
char dlLang[8] = "";
String dlUrl, dlSha;
size_t dlSize = 0;
volatile size_t written = 0;

void dir(const String& lang, String& out) { out = "/n/" + lang; }

bool loadLang(const String& code) {
  String d;
  dir(code, d);
  File f = FFat.open(d + "/meta", "r");
  if (!f) return false;
  uint8_t head[2];
  if (f.read(head, 2) != 2) { f.close(); return false; }
  int n = head[0] | (head[1] << 8);
  if (n < 1 || n > MAX_CLIPS) { f.close(); return false; }
  uint16_t ms[MAX_CLIPS];
  for (int i = 0; i < n; i++) {
    uint8_t b[2];
    if (f.read(b, 2) != 2) { f.close(); return false; }
    ms[i] = b[0] | (b[1] << 8);
  }
  uint8_t z[2];
  activeZeroMs = f.read(z, 2) == 2 ? z[0] | (z[1] << 8) : 0;  // meta sprzed „zera” kończy się tutaj
  f.close();
  memcpy(activeMs, ms, n * sizeof(uint16_t));
  activeCount = n;
  strlcpy(activeLang, code.c_str(), sizeof(activeLang));
  isReady = true;
  return true;
}

// Zapis meta (u16 count, count×u16 ms, potem u16 ms nagrania „zero”, jeśli jest) dla katalogu języka.
bool writeMeta(const String& d, int n, const uint16_t* ms, uint16_t zeroMs) {
  File f = FFat.open(d + "/meta", "w");
  if (!f) return false;
  uint8_t head[2] = {(uint8_t)(n & 0xFF), (uint8_t)(n >> 8)};
  f.write(head, 2);
  for (int i = 0; i < n; i++) {
    uint8_t b[2] = {(uint8_t)(ms[i] & 0xFF), (uint8_t)(ms[i] >> 8)};
    f.write(b, 2);
  }
  if (zeroMs) {
    uint8_t b[2] = {(uint8_t)(zeroMs & 0xFF), (uint8_t)(zeroMs >> 8)};
    f.write(b, 2);
  }
  f.close();
  return true;
}

// Wkompilowany komplet na FFat tylko wtedy, gdy zmieniła się jego wersja (CRC).
void writeEmbedded() {
  String d;
  dir(STATION_NUMBER_LANG, d);
  char crc[12];
  snprintf(crc, sizeof(crc), "%08lx", (unsigned long)STATION_NUMBER_CLIPS_CRC);
  File f = FFat.open(d + "/crc", "r");
  bool upToDate = f && f.readString() == crc;
  if (f) f.close();
  if (upToDate) return;
  Serial.printf("Zapisuję wkompilowane nagrania (%s) na FFat\n", STATION_NUMBER_LANG);
  FFat.mkdir("/n");
  FFat.mkdir(d);
  uint16_t ms[MAX_CLIPS];
  for (int i = 0; i < STATION_NUMBER_COUNT && i < MAX_CLIPS; i++) {
    File out = FFat.open(d + "/" + String(i + 1) + ".mp3", "w");
    if (!out || out.write(STATION_NUMBER_CLIPS[i].data, STATION_NUMBER_CLIPS[i].len) != STATION_NUMBER_CLIPS[i].len) {
      Serial.printf("Błąd zapisu nagrania %d\n", i + 1);
      if (out) out.close();
      return;
    }
    out.close();
    ms[i] = STATION_NUMBER_CLIPS[i].ms;
  }
  File zero = FFat.open(d + "/0.mp3", "w");
  if (!zero || zero.write(STATION_NUMBER_ZERO.data, STATION_NUMBER_ZERO.len) != STATION_NUMBER_ZERO.len) {
    Serial.println("Błąd zapisu nagrania 0");
    if (zero) zero.close();
    return;
  }
  zero.close();
  writeMeta(d, STATION_NUMBER_COUNT, ms, STATION_NUMBER_ZERO.ms);
  File marker = FFat.open(d + "/crc", "w");
  marker.print(crc);
  marker.close();
}

// Jednorazowa migracja starego płaskiego układu (/n/<nr>.mp3 + /n/crc, był język wkompilowany).
void migrateLegacy() {
  if (!FFat.exists("/n/crc")) return;
  for (int i = 1; i <= 99; i++) {
    String p = "/n/" + String(i) + ".mp3";
    if (FFat.exists(p)) FFat.remove(p);
  }
  FFat.remove("/n/crc");
}

void startHttp(HTTPClient& http, NetworkClientSecure& tls, const String& url) {
  tls.useBuiltinCACertBundle();  // pobieramy z GitHuba, certyfikat musi się zgadzać
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(20000);
  http.setReuse(false);
  if (waitForAudio) vTaskDelay(pdMS_TO_TICKS(1500));  // zadanie audio zamyka strumień i zwalnia TLS
  // Build ESP-IDF sprawdza daty certyfikatu (CONFIG_MBEDTLS_HAVE_TIME_DATE). Bez znanego czasu zegar
  // stoi na chwili zbudowania programu i nowszy certyfikat GitHuba wygląda na jeszcze nieważny.
  rtclock::waitValid(10000);
  http.begin(tls, url);
}

String httpError(HTTPClient& http, NetworkClientSecure& tls, int code) {
  if (code > 0) return code == 404 ? String("file not in the release (404)") : "server responded with code " + String(code);
  String e = "no connection to GitHub (" + http.errorToString(code) + ")";
  char buf[80];
  if (tls.lastError(buf, sizeof(buf))) e += String(", TLS: ") + buf;
  if (!rtclock::valid()) e += " (the radio's clock is not set, so certificate dates cannot be checked)";
  return e;
}

// Wiersz numbers.tsv: lang, format, rozmiar, sha256, adres. Adres musi wskazywać to repozytorium.
bool parseLine(const String& line, Lang& l) {
  String f[5];
  int start = 0;
  for (int i = 0; i < 5; i++) {
    int tab = line.indexOf('\t', start);
    if (tab < 0 && i < 4) return false;
    f[i] = tab < 0 ? line.substring(start) : line.substring(start, tab);
    f[i].trim();
    start = tab + 1;
  }
  l.code = f[0];
  int format = f[1].toInt();
  l.size = f[2].toInt();
  l.sha = f[3];
  l.sha.toLowerCase();
  l.url = f[4];
  if (l.code.length() < 2 || l.code.length() >= 8 || format != PACK_FORMAT) return false;
  if (l.size < 64 || l.size > MAX_PACK || l.sha.length() != 64) return false;
  return l.url.startsWith(String(ota::REPO_URL) + "/releases/download/") && l.url.length() < 200;
}

State runCheck() {
  NetworkClientSecure tls;  // przed HTTPClient, który w destruktorze woła stop() na kliencie
  HTTPClient http;
  startHttp(http, tls, String(ota::REPO_URL) + "/releases/latest/download/numbers.tsv");
  int code = http.GET();
  std::vector<Lang> found;
  if (code != HTTP_CODE_OK) {
    error = code == 404 ? String("the latest release has no language list yet") : httpError(http, tls, code);
  } else {
    String body = http.getString();
    int start = 0;
    while (start < (int)body.length() && found.size() < 16) {
      int nl = body.indexOf('\n', start);
      String line = nl < 0 ? body.substring(start) : body.substring(start, nl);
      start = nl < 0 ? body.length() : nl + 1;
      line.trim();
      if (line.isEmpty() || line[0] == '#') continue;
      Lang l;
      if (parseLine(line, l)) found.push_back(l);
      else Serial.printf("Numbers: pomijam wiersz „%s”\n", line.c_str());
    }
  }
  http.end();
  list = found;
  Serial.printf("Numbers: %s\n", found.empty() ? ("brak listy: " + error).c_str() : (String(found.size()) + " języków").c_str());
  return State::Checked;  // lista może być pusta; strona pokaże błąd obok wkompilowanego języka
}

// vTaskDelete() nie wraca, więc obiekty lokalne zadania (HTTPClient, NetworkClientSecure, String)
// nigdy by się nie zwolniły: każde uruchomienie gubiło kilka KB sterty. Dlatego praca jest
// w osobnej funkcji, a zadanie tylko ją woła. Stan ustawia dopiero zadanie, po jej powrocie:
// radio wznawia granie na zmianę stanu, a pamięć połączenia TLS ma być już wtedy wolna.
void checkTask(void*) {
  st = runCheck();
  vTaskDelete(nullptr);
}

// Pobranie paczki do pliku tymczasowego z liczeniem SHA-256, potem rozpakowanie na pliki .mp3.
bool downloadPack(HTTPClient& http, const String& tmp) {
  NetworkClient* in = http.getStreamPtr();
  File out = FFat.open(tmp, "w");
  if (!out) { error = "no space on FFat"; return false; }
  SHA256Builder sha;
  sha.begin();
  static uint8_t buf[2048];
  uint32_t lastData = millis();
  bool ok = true;
  while (written < dlSize) {
    size_t avail = in->available();
    if (avail) {
      size_t n = in->readBytes(buf, min(min(avail, sizeof(buf)), dlSize - written));
      if (n && out.write(buf, n) != n) { error = "FFat write error"; ok = false; break; }
      sha.add(buf, n);
      written += n;
      lastData = millis();
    } else if (!http.connected()) { error = "connection lost during download"; ok = false; break; }
    else if (millis() - lastData > 20000) { error = "server stopped sending data"; ok = false; break; }
    else vTaskDelay(pdMS_TO_TICKS(5));
  }
  out.close();
  uint8_t digest[32];
  sha.calculate();
  sha.getBytes(digest);
  if (!ok) return false;
  char hex[65];
  for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", digest[i]);
  if (dlSha != hex) { error = "SHA-256 checksum mismatch"; return false; }
  return true;
}

// Rozpakowanie paczki z pliku tymczasowego na /n/<lang>/<nr>.mp3 + meta.
bool explodePack(const String& tmp, const String& lang) {
  File f = FFat.open(tmp, "r");
  if (!f) { error = "cannot read downloaded file"; return false; }
  uint8_t head[8];
  if (f.read(head, 8) != 8 || memcmp(head, "SNP1", 4) != 0) { error = "not a number pack"; f.close(); return false; }
  int format = head[4] | (head[5] << 8);
  int n = head[6] | (head[7] << 8);
  if (format != PACK_FORMAT || n < 1 || n > MAX_CLIPS) { error = "unsupported pack format"; f.close(); return false; }
  uint32_t len[MAX_CLIPS];
  uint16_t ms[MAX_CLIPS];
  for (int i = 0; i < n; i++) {
    uint8_t e[6];
    if (f.read(e, 6) != 6) { error = "pack is truncated"; f.close(); return false; }
    len[i] = e[0] | (e[1] << 8) | (e[2] << 16) | ((uint32_t)e[3] << 24);
    ms[i] = e[4] | (e[5] << 8);
  }
  String d;
  dir(lang, d);
  FFat.mkdir("/n");
  FFat.mkdir(d);
  static uint8_t buf[2048];
  for (int i = 0; i < n; i++) {
    File out = FFat.open(d + "/" + String(i + 1) + ".mp3", "w");
    if (!out) { error = "no space on FFat"; f.close(); return false; }
    uint32_t left = len[i];
    while (left) {
      size_t chunk = f.read(buf, min((uint32_t)sizeof(buf), left));
      if (!chunk || out.write(buf, chunk) != chunk) { error = "pack is truncated"; out.close(); f.close(); return false; }
      left -= chunk;
    }
    out.close();
  }
  // Dodatek za nagraniami: "ZERO", len (u32), ms (u16), nagranie „zero”. Starsze paczki go nie mają.
  uint16_t zeroMs = 0;
  uint8_t z[10];
  FFat.remove(d + "/0.mp3");
  if (f.read(z, 10) == 10 && memcmp(z, "ZERO", 4) == 0) {
    uint32_t left = z[4] | (z[5] << 8) | (z[6] << 16) | ((uint32_t)z[7] << 24);
    File out = FFat.open(d + "/0.mp3", "w");
    if (!out) { error = "no space on FFat"; f.close(); return false; }
    while (left) {
      size_t chunk = f.read(buf, min((uint32_t)sizeof(buf), left));
      if (!chunk || out.write(buf, chunk) != chunk) { error = "pack is truncated"; out.close(); f.close(); return false; }
      left -= chunk;
    }
    out.close();
    zeroMs = z[8] | (z[9] << 8);
  }
  f.close();
  return writeMeta(d, n, ms, zeroMs);
}

State runDownload() {
  NetworkClientSecure tls;  // przed HTTPClient, który w destruktorze woła stop() na kliencie
  HTTPClient http;
  String lang(dlLang);
  String tmp = "/n/" + lang + ".tmp";
  Serial.printf("Numbers: pobieram %s z %s\n", lang.c_str(), dlUrl.c_str());
  startHttp(http, tls, dlUrl);
  int code = http.GET();
  bool ok = false;
  if (code != HTTP_CODE_OK) error = httpError(http, tls, code);
  else if (http.getSize() != (int)dlSize) error = "file size differs from the list";
  else if (downloadPack(http, tmp) && explodePack(tmp, lang)) {
    String d;
    dir(lang, d);
    File marker = FFat.open(d + "/crc", "w");
    marker.print(dlSha);
    marker.close();
    ok = loadLang(lang);
    if (ok) {
      Preferences p;
      p.begin("radio", false);
      p.putString("annLang", lang);
      p.end();
    } else error = "cannot load the downloaded language";
  }
  FFat.remove(tmp);
  http.end();
  Serial.printf("Numbers: %s %s\n", lang.c_str(), ok ? "gotowe" : ("nieudane: " + error).c_str());
  return ok ? State::Checked : State::Error;
}

// Jak wyżej: praca w osobnej funkcji, stan po jej powrocie.
void downloadTask(void*) {
  st = runDownload();
  vTaskDelete(nullptr);
}

bool spawn(TaskFunction_t fn, const char* name) {
  // Duży stos: uzgadnianie TLS ze sprawdzaniem certyfikatu. Rdzeń 1, z dala od obsługi sieci
  // (ota.cpp, spawn()); radio na ten czas milczy.
  if (xTaskCreatePinnedToCore(fn, name, 12288, nullptr, 1, nullptr, 1) == pdPASS) return true;
  error = "out of memory for the task";
  st = State::Error;
  return false;
}

}  // namespace

void begin(bool fsReady) {
  if (!fsReady) {
    Serial.println("FFat niedostępny – bez zapowiedzi numerów");
    return;
  }
  migrateLegacy();
  writeEmbedded();
  Preferences p;
  p.begin("radio", true);
  String saved = p.getString("annLang", STATION_NUMBER_LANG);
  p.end();
  if (!loadLang(saved) && saved != STATION_NUMBER_LANG) {
    Serial.printf("Numbers: brak języka %s na FFat, wracam do %s\n", saved.c_str(), STATION_NUMBER_LANG);
    loadLang(STATION_NUMBER_LANG);
  }
}

bool ready() { return isReady; }
int count() { return activeCount; }
uint16_t clipMs(int index) { return index >= 0 && index < activeCount ? activeMs[index] : 0; }
void clipPath(int index, char* buf, size_t len) { snprintf(buf, len, "/n/%s/%d.mp3", activeLang, index + 1); }
const char* active() { return activeLang; }

uint32_t writeDigits(int value, const char* path) {
  if (!isReady || value < 0 || value > 999 || count() < 9) return 0;
  // „Zero” aktywnego języka, a gdy jego paczka jest sprzed dodatku z zerem — wkompilowane.
  String zeroPath = String("/n/") + (activeZeroMs ? activeLang : STATION_NUMBER_LANG) + "/0.mp3";
  uint16_t zeroMs = activeZeroMs ? activeZeroMs : STATION_NUMBER_ZERO.ms;
  File out = FFat.open(path, "w");
  if (!out) return 0;
  // Nagrania to same ramki MP3 tego samego formatu (bez ID3 i Xing), więc wystarczy je skleić.
  String digits(value);
  bool ok = true;
  uint32_t ms = 0;
  for (char c : digits) {
    char clip[24];
    if (c == '0') strlcpy(clip, zeroPath.c_str(), sizeof clip);
    else clipPath(c - '1', clip, sizeof clip);
    File in = FFat.open(clip, "r");
    if (!in) { ok = false; break; }
    uint8_t buf[512];
    for (size_t n; (n = in.read(buf, sizeof buf)) > 0;) ok &= out.write(buf, n) == n;
    in.close();
    ms += c == '0' ? zeroMs : clipMs(c - '1');
  }
  out.close();
  return ok ? ms : 0;
}
const char* embedded() { return STATION_NUMBER_LANG; }

bool isPresent(const String& code) {
  String d;
  dir(code, d);
  return FFat.exists(d + "/meta");
}

bool startCheck(bool waitAudio) {
  if (busy()) return false;
  error = "";
  waitForAudio = waitAudio;
  st = State::Checking;
  return spawn(checkTask, "numCheck");
}

bool setLang(const String& code, bool waitAudio, String& err) {
  if (busy()) { err = "a check or download is already running"; return false; }
  if (code == activeLang && isReady) return true;
  if (loadLang(code)) {  // już na FFat
    Preferences p;
    p.begin("radio", false);
    p.putString("annLang", code);
    p.end();
    return true;
  }
  for (const Lang& l : list) {
    if (l.code != code) continue;
    strlcpy(dlLang, code.c_str(), sizeof(dlLang));
    dlUrl = l.url;
    dlSha = l.sha;
    dlSize = l.size;
    written = 0;
    error = "";
    waitForAudio = waitAudio;
    st = State::Downloading;
    if (spawn(downloadTask, "numDl")) return true;
    err = error;
    return false;
  }
  err = "this language is not on the list; check the list first";
  return false;
}

State state() { return st; }
bool busy() { return st == State::Checking || st == State::Downloading; }

String statusJson() {
  static const char* NAMES[] = {"idle", "checking", "checked", "downloading", "error"};
  State s = st;
  String json = String("{\"active\":\"") + jsonEscape(activeLang) + "\",\"embedded\":\"" + STATION_NUMBER_LANG +
                "\",\"ready\":" + (isReady ? "true" : "false") + ",\"state\":\"" + NAMES[(int)s] + "\"";
  if (s == State::Error) json += ",\"error\":\"" + jsonEscape(error) + "\"";
  if (s == State::Downloading) json += ",\"lang\":\"" + jsonEscape(dlLang) + "\",\"done\":" + String(written) + ",\"size\":" + String(dlSize);
  json += ",\"langs\":[";
  // Zbiór kodów: wkompilowany + katalogi z meta na FFat (pobrane wcześniej) + lista z wydania.
  std::vector<String> codes;
  auto add = [&](const String& c) {
    for (const String& x : codes)
      if (x == c) return;
    codes.push_back(c);
  };
  add(STATION_NUMBER_LANG);
  File root = FFat.open("/n");
  if (root && root.isDirectory()) {
    for (File e = root.openNextFile(); e; e = root.openNextFile()) {
      if (!e.isDirectory()) continue;
      String name = e.name();
      int slash = name.lastIndexOf('/');
      String code = slash >= 0 ? name.substring(slash + 1) : name;
      if (FFat.exists("/n/" + code + "/meta")) add(code);
    }
  }
  if (s != State::Checking)
    for (const Lang& l : list) add(l.code);

  bool first = true;
  for (const String& code : codes) {
    size_t size = 0;
    for (const Lang& l : list)
      if (l.code == code) size = l.size;
    String d;
    dir(code, d);
    json += String(first ? "" : ",") + "{\"code\":\"" + jsonEscape(code) + "\",\"present\":" +
            (FFat.exists(d + "/meta") ? "true" : "false") + ",\"size\":" + String(size) + "}";
    first = false;
  }
  return json + "]}";
}

}  // namespace numbers
