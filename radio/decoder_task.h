#pragma once
#include "Audio.h"

// Zadanie dekodowania biblioteki ("PeriodicTask") ma stały stos 3700 B (4.0.1: 4100 B) w statycznej
// tablicy, bez ustawienia. Dekoder Opus (CELT) schodzi rekurencyjnie w quant_partition() tym głębiej,
// im więcej bitów na pasmo, i na strumieniach Opus o wysokim bitrate przepełniał ten stos (coredump
// 2026-12-09: „Stack canary watchpoint triggered (PeriodicTask)”, 3568 B zajęte, restart). Dlatego
// po setPinout() zatrzymujemy zadanie biblioteki i uruchamiamy tę samą pętlę (audioTaskWrapper) na
// większym stosie. Składowe są prywatne; jawna instancja szablonu omija kontrolę dostępu legalnie.
// Statyczny stos biblioteki (xAudioStack, 4,1 KB wewnętrznego RAM) zostaje przy tym nieużywany;
// bez łatania biblioteki nie da się go zwolnić.
// Wołaj zaraz po audio.setPinout(); false = brak pamięci na stos (wtedy nie ma dźwięku).
bool enlargeDecoderStack(Audio& audio);

// Biblioteka 4.0.1 przedstawia się jako Chrome także przy przekierowaniu (httpPrint); 4.0.0 robiła
// to jako VLC. StreamTheWorld (np. Highway 1) daje przeglądarce tylko 32 KB i przestaje wysyłać, więc
// stacja w kółko łączyła się od nowa. Flaga m_f_alternative_user_agent (zerowana w connecttohost)
// przełącza httpPrint na VLC; ustawiaj ją zaraz po connecttohost().
void useVlcUserAgent(Audio& audio);
