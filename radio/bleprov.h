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
bool tick();                     // w loop(): zapis sieci i restart po udanym połączeniu; true raz, zaraz po nim
bool active();                   // ktoś jest połączony przez Bluetooth albo trwa łączenie z siecią
bool available();                // build ma Bluetooth
// Po konfiguracji przez Bluetooth radio mówi adres raz zaraz po połączeniu, a potem przy najwyżej
// dwóch kolejnych startach, chyba że wcześniej zostanie otwarta strona radia (jej skrypt pyta
// o /api/wifi?page=1; samo zapytanie o „/”, np. ze skanera sieci, nie wystarcza).
bool takeSayAddress();  // ten start ma powiedzieć adres (zmniejsza licznik)
void addressSeen();

}  // namespace bleprov
