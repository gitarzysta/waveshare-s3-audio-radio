#pragma once
#include <Arduino.h>

// Ustawienie Wi-Fi przez Bluetooth (aplikacja Espressif „ESP BLE Provisioning”), tylko w trybie
// konfiguracji, obok hotspotu. Radio ogłasza się jako PROV_<nazwa>; aplikacja podaje sieć i hasło,
// radio łączy się z nią przy włączonym hotspocie, a po udanym połączeniu zapisuje sieć na liście
// wifinet (sterownik Wi-Fi niczego nie zapisuje) i się restartuje. Bluetooth działa tylko w buildzie
// ESP-IDF z włączonym NimBLE; w pozostałych funkcje nic nie robią.
namespace bleprov {

void start(const String& name);  // po włączeniu hotspotu
void release();                  // zwykła praca: pamięć Bluetooth wraca do sterty (do restartu)
void tick();                     // w loop(): zapis sieci i restart po udanym połączeniu
bool active();                   // ktoś jest połączony przez Bluetooth albo trwa łączenie z siecią
bool available();                // build ma Bluetooth

}  // namespace bleprov
