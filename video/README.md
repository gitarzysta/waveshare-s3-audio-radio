# Film instruktażowy radia (EN)

Odpowiedź na issue #1 („Could you create some videos or images to demonstrate this?”). Jeden film po angielsku:
urządzenie i jego zachowanie, przyciski, sygnały diod, panel WWW. Bez podziału na części i bez numerów rozdziałów.

## Pliki

| Plik | Co to jest |
|---|---|
| `script.json` | Scenariusz: kolejne wypowiedzi lektora. `id` (nazwa, nie numer), `shot` (`camera` / `screen` / `phone`), `show` (co nagrać), `text` (co mówi lektor; nie trafia na ekran), `speech` (wymowa dla lektora, gdy inna niż `text`, np. „Key one”, „radio dot local”) |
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

Nie dawaj w `id` ani na ekranie numerów części — wstawka w środku niczego wtedy nie przesuwa.

Film nie ma napisów z tekstem lektora. Na ekranie mogą być tylko podpisy elementów (np. nazwy przycisków w `board-buttons`).

## Do nagrania

Wszystko w filmie jest po angielsku: lektor, panel, telefon i to, co mówi radio.

- Firmware z angielskim panelem (od commitu 5db4d46) — wgraj go przed nagrywaniem ekranu.
- Panel: pod globusem wybierz English. Wybór trzyma przeglądarka osobno dla każdego adresu, więc ustaw go pod `radio.local`, `radio`, adresem IP i w hotspocie pod `192.168.4.1` (przeglądarka po polsku sama wybierze polski).
- Telefon do ujęć `setup-*` z systemem po angielsku (lista sieci Wi-Fi, okno logowania do hotspotu).
- Zapowiedzi numerów stacji są po polsku, więc w filmie są wyłączone: zakładka Stations, „Number announcement” odznaczone, zanim zaczniesz nagrywać. Scenariusz o nich nie mówi.
- Strefa czasowa (otwarty PR 3) i inne zmiany z otwartych PR nie są w scenariuszu; po ich scaleniu dopisz wypowiedzi.
- W ujęciu `board-buttons` podpisz przyciski na ekranie (Key1, Key2, Key3, BOOT, RESET), bo lektor dalej mówi tylko nazwami.
