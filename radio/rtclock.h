#pragma once
#include <Arduino.h>
#include <time.h>

// Zegar radia: czas z układu PCF85063 (I2C 0x51, trzyma UTC) od razu po starcie, potem z NTP.
// Zegar systemowy nigdy nie jest wcześniejszy niż chwila zbudowania programu: bez układu, z układem
// po zaniku zasilania albo z czasem sprzed zbudowania radio startuje od tej chwili (źródło Build)
// i taki czas nie liczy się jako znany (budzik, zegar na stronie, nagłówek Date).
namespace rtclock {

enum class Source : uint8_t { None, Build, Rtc, Network };

// Najwcześniejszy czas, jaki radio przyjmie. __DATE__/__TIME__ to w wydaniach UTC (czas commita
// z SOURCE_DATE_EPOCH), ale w buildzie lokalnym czas lokalny komputera, do 14 h przed UTC – stąd
// zapas, bez którego świeżo zbudowany program odrzucałby prawdziwy czas z NTP.
time_t floorTime();

// Wołaj po Wire.begin() (board::begin()), przed Wi-Fi: ustawia zegar systemowy z układu albo
// na floorTime().
void begin();

// Wołaj w loop(): po synchronizacji z NTP zapisuje czas do układu (gdy różni się o ponad 1 s
// albo układ zgłasza zatrzymanie oscylatora).
void tick();

Source source();
const char* sourceName();  // "none", "build", "rtc", "network" – dla /api/status
inline bool valid() { return source() >= Source::Rtc; }

// Czeka najwyżej ms na znany czas (układ albo NTP). Dla połączeń, w których liczą się daty
// certyfikatu serwera: zaraz po starcie bez układu NTP mógł jeszcze nie odpowiedzieć.
bool waitValid(uint32_t ms);

}  // namespace rtclock
