# Film instruktażowy radia (EN)

Odpowiedź na issue #1 („Could you create some videos or images to demonstrate this?”). Jeden film po angielsku:
urządzenie i jego zachowanie, przyciski, sygnały diod, panel WWW. Bez podziału na części i bez numerów rozdziałów.

## Pliki

| Plik | Co to jest |
|---|---|
| `script.json` | Scenariusz: kolejne wypowiedzi lektora. `id` (nazwa, nie numer), `shot` (`camera` / `screen` / `phone`), `show` (co nagrać), `text` (napisy), `speech` (wymowa dla lektora, gdy inna niż `text`, np. „Key one”, „radio dot local”) |
| `shotlist.md` | Lista ujęć do nagrania, generowana: `python video/shotlist.py` |
| `voices.py` | Kandydaci na lektora i strona do porównania; `--pick <nazwa>` wybiera głos |
| `narrate.py` | Nagrywa lektora do wszystkich wypowiedzi, przygotowuje pliki do montażu i podgląd całości |
| `check_words.py` | Whisper large-v3-turbo sprawdza, czy lektor powiedział tekst ze scenariusza (różnice US/UK w pisowni można pominąć) |
| `vox.py` | Wspólne: model, pomiary, ffmpeg |
| `voice/` | Wybrany lektor (`narrator.wav` + tekst wzorca) |
| `work/` | Wyniki (poza gitem) |

## Lektor

Ta sama klasa co w filmach UIAutomationTool: VoxCPM2 (2B, 48 kHz), głos zaprojektowany z opisu, a potem klonowany
do każdej wypowiedzi, `cfg 2.0`, 20 kroków, kontrola cichej końcówki (< −55 dB) i tła nie gorszego niż wzorzec głosu + 8 dB (dla A2 wychodzi −60 dB jak wtedy).
Wybrany lektor: US-M2 (Amerykanin ok. 40, lektor kursów).
Model i venv nie są kopiowane — skrypty biorą je z `VOXCPM_DIR` (domyślnie `D:\c#\Prywatne\UIAutomationTool-film\narzedzia\voxcpm2`).
Wśród kandydatów jest też `A2en`: sam głos A2 z tamtych filmów czytający po angielsku.

```powershell
$env:VOXCPM_DIR = "D:\c#\Prywatne\UIAutomationTool-film\narzedzia\voxcpm2"
& "$env:VOXCPM_DIR\venv\Scripts\python.exe" video\voices.py             # kandydaci -> work\voices\porownanie.html
& "$env:VOXCPM_DIR\venv\Scripts\python.exe" video\voices.py --pick US-M2
& "$env:VOXCPM_DIR\venv\Scripts\python.exe" video\narrate.py            # cały lektor (ok. 25 s na wypowiedź na RTX 4060)
& "$env:VOXCPM_DIR\venv\Scripts\python.exe" video\check_words.py       # przekręcone słowa
python video\shotlist.py                                                # lista ujęć z czasami
```

## Dogrywki

Wypowiedzi rozpoznaje `id`, więc kolejność i liczba mogą się zmieniać:

- nowa wypowiedź: dopisz obiekt w dowolnym miejscu `script.json` z nowym `id` i uruchom `narrate.py` — nagra tylko ją;
- zmiana tekstu: popraw `text` / `speech` — `narrate.py` nagra tę jedną od nowa;
- źle brzmi, tekst dobry: `narrate.py --redo <id> [<id> ...]` (inne ziarno, kolejny „take”);
- po każdej dogrywce `check_words.py` (sprawdza tylko nowe nagrania); gdy to samo słowo wychodzi źle w kolejnych podejściach, przeredaguj zdanie, np. „comet means” → „comet circling the ring means”;
- `narrate.py --status` pokazuje, co jest nagrane, zmienione i co nie spełniło warunków jakości.

Nie dawaj w `id`, napisach ani na ekranie numerów części — wstawka w środku niczego wtedy nie przesuwa.

## Do nagrania

- Panel w wersji angielskiej (strona z `data-i` i słownikiem `i18n_pl.h`) — wgraj firmware z tą zmianą przed nagrywaniem ekranu.
- Strefa czasowa (otwarty PR 3) i inne zmiany z otwartych PR nie są w scenariuszu; po ich scaleniu dopisz wypowiedzi.
- W ujęciu `board-buttons` podpisz przyciski na ekranie (Key1, Key2, Key3, BOOT, RESET), bo lektor dalej mówi tylko nazwami.
