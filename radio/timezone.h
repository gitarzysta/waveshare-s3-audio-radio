#pragma once
#include <Arduino.h>

#include "webgz.h"

// Strefa czasowa: nazwa IANA (np. Europe/Warsaw) w Preferences "tz", reguła POSIX z tabeli
// timezones.h (generuje ją tools/gen_timezones.py). Wykrywanie i zapis to dwa kroki: na żądanie ze
// strony radio pyta usługę geolokalizacji po adresie IP (ip-api.com, zwykłe HTTP, bez drugiego
// połączenia TLS obok strumienia) i podaje wynik jako propozycję; strefę zmienia dopiero zapis.
// Samo z siebie radio nie pyta: nie ujawnia usłudze z zewnątrz swojego adresu IP, a zła lokalizacja
// (VPN, brama operatora komórkowego) nie przestawia po cichu budzika.
namespace tz {

constexpr const char* DEFAULT_NAME = "Europe/Warsaw";

enum class Detect : uint8_t { Idle, Running, Done, Failed };

// Wołaj w setup() przed configTzTime(): czyta zapisaną strefę.
void begin();
// Wołaj w loop(): odbiera wynik wykrywania.
void tick();

const String& name();
const char* posix();  // reguła dla configTzTime() / setenv("TZ")

// Zapisuje strefę (nazwa z tabeli albo stara nazwa) i od razu ją stosuje.
bool set(const String& name, String& error);
bool startDetect();  // wykrywanie na żądanie (przycisk na stronie); wynik w json(), bez zapisu

String json();             // /api/tz
const webgz::Asset& table();  // cała tabela (spakowana) dla strony: lista do wyboru i stare nazwy

}  // namespace tz
