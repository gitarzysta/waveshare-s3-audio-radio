#pragma once
#include "Audio.h"

// Zadanie dekodowania biblioteki ("PeriodicTask") ma stały stos 3700 B (4.0.1: 4100 B) w statycznej
// tablicy, bez ustawienia. Dekoder Opus (CELT) schodzi rekurencyjnie w quant_partition() tym głębiej,
// im więcej bitów na pasmo, i na strumieniach Opus o wysokim bitrate przepełniał ten stos (coredump
// 2026-12-09: „Stack canary watchpoint triggered (PeriodicTask)”, 3568 B zajęte, restart). Dlatego
// po setPinout() zatrzymujemy zadanie biblioteki i uruchamiamy tę samą pętlę (audioTaskWrapper) na
// większym stosie. Składowe są prywatne; jawna instancja szablonu omija kontrolę dostępu legalnie.
// Statyczny stos biblioteki (xAudioStack) zostaje przy tym nieużywany; bez łatania biblioteki nie
// da się go zwolnić.
// Wołaj zaraz po audio.setPinout(); false = brak pamięci na stos (wtedy nie ma dźwięku).
bool enlargeDecoderStack(Audio& audio);
