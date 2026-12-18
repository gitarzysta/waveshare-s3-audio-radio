#pragma once

// Wersja oprogramowania. Budowania arduino-cli zostają "dev". Build ESP-IDF (idf/), z którego
// powstają wydania, podaje wersję z linii poleceń (RADIO_VERSION w idf/main/CMakeLists.txt,
// np. "1.5.2", lokalnie "1.5.2+idf"). Aktualizacja OTA porówna ją z wersją z wydania.
#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif
