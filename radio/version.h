#pragma once

// Wersja oprogramowania. Przy wydaniu (GitHub Actions, tag v*) plik jest nadpisywany numerem
// z tagu; lokalne budowania zostają "dev". Aktualizacja OTA porówna ją z wersją z wydania.
// Build ESP-IDF (idf/) podaje własną wersję z linii poleceń, np. "1.5.0+idf".
#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif
