#pragma once
#include <Arduino.h>

// Zapowiedź numeru stacji w wielu językach (wariant B). Jeden komplet nagrań jest wkompilowany
// w firmware (station_numbers.h, język numbers::embedded(), działa offline od razu); pozostałe
// radio pobiera na żądanie jako paczki numbers-<lang>.bin z wydań na GitHubie na partycję FFat
// (/n/<lang>/<nr>.mp3 + meta). Wybór języka jest ogólnourządzeniowy (Preferences „radio”, klucz
// annLang), niezależny od języka strony. Nagrania wkompilowane zawłaszcza ten moduł, żeby nie
// dublować ich w drugiej jednostce kompilacji.
namespace numbers {

constexpr uint16_t PACK_FORMAT = 1;  // nagłówek paczki: "SNP1", format (u16), count (u16), ...

enum class State : uint8_t { Idle, Checking, Checked, Downloading, Error };

// setup() po zamontowaniu FFat: zapis wkompilowanego kompletu na FFat, wczytanie aktywnego języka.
void begin(bool fsReady);

bool ready();                                     // aktywny język gotowy do grania
int count();                                      // liczba nagrań aktywnego języka
uint16_t clipMs(int index);                       // długość nagrania [ms], 0 poza zakresem
void clipPath(int index, char* buf, size_t len);  // /n/<lang>/<index+1>.mp3
const char* active();                             // kod aktywnego języka
const char* embedded();                           // kod języka wkompilowanego (domyślnego)
bool isPresent(const String& code);               // nagrania języka są już na FFat (bez pobierania)
// Liczba (0..999) cyfra po cyfrze w jednym pliku MP3: nagrania 1..9 aktywnego języka i jego „zero”
// (0.mp3 z dodatku paczki; gdy paczka go nie ma — wkompilowane). Do wypowiedzenia adresu IP.
// Zwraca długość nagrania w ms, 0, gdy nie ma nagrań.
uint32_t writeDigits(int value, const char* path);

// Pobranie listy języków z wydania (numbers.tsv). waitAudio = radio właśnie milknie (zwalnia TLS).
bool startCheck(bool waitAudio);
// Ustawienie języka: jest na FFat → od razu; brak → pobranie paczki z ostatnio pobranej listy.
bool setLang(const String& code, bool waitAudio, String& error);

State state();
bool busy();  // trwa sprawdzanie albo pobieranie: radio musi milczeć (drugie TLS nie mieści się)
String statusJson();

}  // namespace numbers
