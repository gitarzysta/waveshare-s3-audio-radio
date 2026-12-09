#pragma once
#include <Arduino.h>

// Strefa czasowa: nazwa IANA (np. Europe/Warsaw) w Preferences "tz", reguła POSIX z tabeli
// timezones.h (generuje ją tools/gen_timezones.py). Tryb automatyczny pyta po połączeniu z Wi-Fi
// usługę geolokalizacji po adresie IP (ip-api.com, zwykłe HTTP, bez drugiego połączenia TLS obok
// strumienia) i ustawia strefę, jeśli jest inna niż zapisana. Domyślnie wyłączony: bez zgody
// użytkownika radio nie ujawnia usłudze z zewnątrz swojego adresu IP, a zła lokalizacja (VPN, brama
// operatora komórkowego) nie przestawia po cichu budzika.
namespace tz {

constexpr const char* DEFAULT_NAME = "Europe/Warsaw";

enum class Detect : uint8_t { Idle, Running, Done, Failed };

// Wołaj w setup() przed configTzTime(): czyta zapisaną strefę.
void begin();
// Wołaj w loop(); online = połączone z Wi-Fi. Uruchamia wykrywanie i stosuje jego wynik.
void tick(bool online);

const String& name();
const char* posix();  // reguła dla configTzTime() / setenv("TZ")
bool autoDetect();

// Zapisuje strefę (nazwa z tabeli albo stara nazwa) i tryb; od razu ją stosuje.
// Włączenie trybu automatycznego od razu uruchamia wykrywanie.
bool set(const String& name, bool autoOn, String& error);
bool startDetect();  // wykrywanie na żądanie (przycisk na stronie)

String json();             // /api/tz
const char* table();       // cała tabela (PROGMEM) dla strony: lista do wyboru i stare nazwy

}  // namespace tz
