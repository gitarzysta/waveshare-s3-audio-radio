#include "rtclock.h"

#include <Wire.h>
#include <esp_sntp.h>
#include <sys/time.h>

namespace rtclock {
namespace {

constexpr uint8_t PCF85063_ADDR = 0x51;
constexpr uint8_t REG_CONTROL1 = 0x00;
constexpr uint8_t REG_SECONDS = 0x04;  // dalej: minuty, godziny, dzień, dzień tygodnia, miesiąc, rok
constexpr uint8_t CTRL_EXT_TEST = 0x80;
constexpr uint8_t CTRL_STOP = 0x20;
constexpr uint8_t CTRL_12H = 0x02;
constexpr uint8_t SECONDS_OS = 0x80;  // oscylator stał (zanik zasilania): czas jest nieważny

// Dni od 1970-01-01 (kalendarz gregoriański), bez mktime(), które liczy w strefie lokalnej.
constexpr int32_t daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  int era = y / 400;
  int yoe = y - era * 400;
  int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

constexpr time_t epoch(int y, int mo, int d, int h, int mi, int s) {
  return (time_t)daysFromCivil(y, mo, d) * 86400 + h * 3600 + mi * 60 + s;
}

// __DATE__ = "Dec  9 2026", __TIME__ = "13:05:59"
constexpr time_t buildTime() {
  const char* d = __DATE__;
  const char* t = __TIME__;
  const char* names = "JanFebMarAprMayJunJulAugSepOctNovDec";
  int month = 1;
  for (int i = 0; i < 12; i++)
    if (d[0] == names[i * 3] && d[1] == names[i * 3 + 1] && d[2] == names[i * 3 + 2]) month = i + 1;
  auto num = [](const char* p, int n) {
    int v = 0;
    for (int i = 0; i < n; i++) v = v * 10 + (p[i] == ' ' ? 0 : p[i] - '0');
    return v;
  };
  return epoch(num(d + 7, 4), month, num(d + 4, 2), num(t, 2), num(t + 3, 2), num(t + 6, 2));
}

constexpr time_t FLOOR = buildTime() - 14 * 3600;

volatile Source src = Source::None;
volatile bool writePending = false;  // NTP podał czas, układ czeka na zapis
bool present = false;                // układ odpowiada na I2C

bool readRegs(uint8_t reg, uint8_t* buf, uint8_t n) {
  Wire.beginTransmission(PCF85063_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(PCF85063_ADDR, n) != n) return false;
  for (uint8_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}

bool writeRegs(uint8_t reg, const uint8_t* buf, uint8_t n) {
  Wire.beginTransmission(PCF85063_ADDR);
  Wire.write(reg);
  Wire.write(buf, n);
  return Wire.endTransmission() == 0;
}

int fromBcd(uint8_t v, int min, int max) {
  int n = (v >> 4) * 10 + (v & 0x0F);
  return (v & 0x0F) <= 9 && n >= min && n <= max ? n : -1;
}

uint8_t toBcd(int n) { return (n / 10) << 4 | n % 10; }

// Czas z układu. Zwraca nullptr albo powód, dla którego czasu nie ma (do logu).
const char* readChip(time_t& out) {
  uint8_t r[REG_SECONDS + 7];
  if (!readRegs(REG_CONTROL1, r, sizeof(r))) return "nie odpowiada";
  const uint8_t* t = r + REG_SECONDS;
  if (t[0] & SECONDS_OS) return "oscylator stał";
  if (r[REG_CONTROL1] & (CTRL_STOP | CTRL_12H | CTRL_EXT_TEST)) return "zatrzymany albo w trybie 12 h";
  int s = fromBcd(t[0], 0, 59), mi = fromBcd(t[1], 0, 59), h = fromBcd(t[2], 0, 23);
  int d = fromBcd(t[3], 1, 31), mo = fromBcd(t[5] & 0x1F, 1, 12), y = fromBcd(t[6], 0, 99);
  if (s < 0 || mi < 0 || h < 0 || d < 0 || mo < 0 || y < 0) return "błędna data";
  out = epoch(2000 + y, mo, d, h, mi, s);
  return nullptr;
}

// Zapis przy zatrzymanym liczniku: po zdjęciu STOP układ dolicza pierwszą sekundę po 0,5 s,
// więc wołane w połowie sekundy (tick()) trafia w jej granicę. Kasuje też znacznik OS.
bool writeChip(time_t t) {
  tm g;
  gmtime_r(&t, &g);
  if (g.tm_year < 100 || g.tm_year > 199) return false;  // układ liczy lata 2000–2099
  // Reszta Control_1 zostaje, jak była – w tym CAP_SEL (pojemność kwarcu, po włączeniu zasilania
  // 7 pF): na AUDIO-Board układ chodzi przy 7 pF dokładniej niż przy 12,5 pF z przykładów Waveshare.
  uint8_t ctrl;
  if (!readRegs(REG_CONTROL1, &ctrl, 1)) return false;
  ctrl &= ~(CTRL_EXT_TEST | CTRL_STOP | CTRL_12H);
  uint8_t stop = ctrl | CTRL_STOP;
  uint8_t regs[7] = {toBcd(g.tm_sec),  toBcd(g.tm_min),     toBcd(g.tm_hour),      toBcd(g.tm_mday),
                     (uint8_t)g.tm_wday, toBcd(g.tm_mon + 1), toBcd(g.tm_year - 100)};
  return writeRegs(REG_CONTROL1, &stop, 1) && writeRegs(REG_SECONDS, regs, sizeof(regs)) &&
         writeRegs(REG_CONTROL1, &ctrl, 1);
}

void setSystem(time_t t, suseconds_t us = 0) {
  timeval tv = {t, us};
  settimeofday(&tv, nullptr);
}

void printTime(const char* what, time_t t) {
  tm g;
  gmtime_r(&t, &g);
  char buf[24];
  strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &g);
  Serial.printf("Zegar: %s %s UTC\n", what, buf);
}

}  // namespace

time_t floorTime() { return FLOOR; }

void begin() {
  time_t t = 0;
  const char* why = readChip(t);
  present = !why || strcmp(why, "nie odpowiada") != 0;
  if (!why && t < FLOOR) why = "czas sprzed zbudowania programu";
  if (!why) {
    setSystem(t, 500000);  // układ podaje pełne sekundy; pół sekundy to środek błędu
    src = Source::Rtc;
    printTime("z układu RTC", t);
    return;
  }
  Serial.printf("Zegar: układ RTC – %s\n", why);
  // Po restarcie bez zaniku zasilania zegar systemowy idzie dalej; cofać go nie trzeba, ale
  // czy pochodził z sieci, nie wiadomo, więc do odpowiedzi NTP też jest nieznany.
  bool kept = time(nullptr) >= FLOOR;
  if (!kept) setSystem(FLOOR);
  src = Source::Build;
  printTime(kept ? "nieznany, zostaje czas sprzed restartu," : "nieznany, start od zbudowania programu,", time(nullptr));
}

void tick() {
  if (!writePending) return;
  timeval now;
  gettimeofday(&now, nullptr);
  if (now.tv_usec < 500000 || now.tv_usec > 600000) return;  // patrz writeChip()
  writePending = false;
  time_t chip;
  if (!readChip(chip) && chip >= now.tv_sec - 1 && chip <= now.tv_sec + 1) return;  // idzie dobrze
  if (writeChip(now.tv_sec)) printTime("zapisany w układzie RTC", now.tv_sec);
  else Serial.println("Zegar: zapis do układu RTC nie powiódł się");
}

Source source() { return src; }

bool waitValid(uint32_t ms) {
  for (uint32_t start = millis(); !valid() && millis() - start < ms;) vTaskDelay(pdMS_TO_TICKS(100));
  return valid();
}

const char* sourceName() {
  static const char* const names[] = {"none", "build", "rtc", "network"};
  return names[(int)src];
}

}  // namespace rtclock

// Zastępuje słabą funkcję lwIP, którą SNTP ustawia zegar: czas sprzed zbudowania programu
// (zepsuty albo podstawiony serwer) w ogóle nie trafia do zegara systemowego. Wołana z zadania
// sieci, więc układ RTC zapisuje dopiero tick() w loop().
extern "C" void sntp_sync_time(struct timeval* tv) {
  if (tv->tv_sec < rtclock::FLOOR) {
    Serial.printf("Zegar: NTP podał czas sprzed zbudowania programu (%lld) – pomijam\n", (long long)tv->tv_sec);
    return;
  }
  settimeofday(tv, nullptr);
  sntp_set_sync_status(SNTP_SYNC_STATUS_COMPLETED);
  rtclock::src = rtclock::Source::Network;
  if (rtclock::present) rtclock::writePending = true;
}
