#pragma once
#include <Arduino.h>
#include <WebServer.h>

// Teksty strony spakowane gzipem (radio/web_gz.h, generuje tools/gen_web_gz.py; nie ma go
// w repozytorium). Przeglądarka dostaje je tak, jak są (Content-Encoding: gzip); klient, który nie
// przyjmuje gzip (np. curl bez --compressed), dostaje treść rozpakowaną w locie funkcją inflate
// z ROM układu (miniz), więc rozpakowywanie nie zajmuje miejsca w programie.
namespace webgz {

struct Asset {
  const uint8_t* gz;  // cały plik gzip: nagłówek 10 B, dane deflate, CRC32 i długość
  uint32_t gzLen;
  uint32_t len;       // długość po rozpakowaniu
};

// Nagłówek, który serwer musi zbierać (collectHeaders), żeby send() wiedział, czy wolno gzip.
constexpr const char* ACCEPT_ENCODING = "Accept-Encoding";

// Odpowiedź z treścią a: spakowana, gdy klient przyjmuje gzip, inaczej rozpakowana kawałkami.
// Nagłówki ustawione wcześniej (np. Cache-Control) idą razem z nią.
void send(WebServer& server, int code, const char* type, const Asset& a);

// Cała treść rozpakowana do nowego bufora (PSRAM, jeśli jest) zakończonego zerem; zwolnij free().
// nullptr przy braku pamięci albo uszkodzonych danych.
char* inflate(const Asset& a);

}  // namespace webgz
