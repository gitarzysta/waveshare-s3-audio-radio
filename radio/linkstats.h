#pragma once
#include <Arduino.h>

// Jakość łącza widziana od strony radia: segmenty TCP z danymi, dziury w strumieniu (zgubiony albo
// przestawiony pakiet; liczona raz, choć czekają za nią wszystkie następne segmenty), segmenty
// poza kolejnością i powtórzone (serwer wysłał ponownie to, co już mamy). RSSI tego nie pokazuje,
// a przy prawdziwych stacjach nie widać strony serwera. Liczone są tylko połączenia wychodzące
// (strumień, aktualizacje), nie strona WWW. Liczniki daje haczyk lwIP, który ma tylko build ESP-IDF
// (idf/); w arduino-cli available() = false.
namespace linkstats {

struct Counts {
  uint32_t segs = 0;  // segmenty z danymi
  uint32_t ooo = 0;   // poza kolejnością (czekały na brakujący segment)
  uint32_t gaps = 0;  // dziury: zgubione albo przestawione miejsca w strumieniu, każde liczone raz
  uint32_t dup = 0;   // powtórzone
};

// Ramki odebrane z sieci Wi-Fi (interfejs stacji), według adresu docelowego: do radia, grupowe
// (multicast) i do wszystkich (broadcast). Każdą obsługuje rdzeń 0, zanim cokolwiek z nią zrobimy,
// więc ruch w sieci, także nie do radia, zabiera mu czas: po tym widać sieć, w której dużo się dzieje.
struct Frames {
  uint32_t uni = 0;
  uint32_t multi = 0;
  uint32_t bcast = 0;
};

bool available();
Counts total();       // od startu
Counts lastMinute();  // przyrost w ostatniej minucie (dokładność 10 s)
Frames rxTotal();
Frames rxLastMinute();
void tick();          // z loop(): próbka co 10 s do licznika z ostatniej minuty

}  // namespace linkstats
