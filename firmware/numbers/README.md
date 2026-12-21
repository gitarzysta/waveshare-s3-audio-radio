# Paczki nagrań liczebników (zapowiedź numeru stacji)

Zapowiedź numeru stacji ma jeden komplet **wkompilowany** w firmware
(`radio/station_numbers.h`, język `STATION_NUMBER_LANG`, działa offline) oraz dowolną liczbę
**paczek do pobrania** na FFat (wariant B). Radio dociąga je z wydań na GitHubie i zapisuje w
`/n/<lang>/` na partycji FFat; wybór języka jest w panelu (zakładka Stan → „Zapowiedź numeru").

Paczki `numbers-<lang>.bin` są **zakomitowane tutaj** jako gotowe pliki, bo GitHub Actions nie ma
modelu głosu Pipera. Workflow wydań tylko je publikuje i generuje `numbers.tsv`
(`tools/numbers_index.py`).

## Generowanie (lokalnie, Piper)

Wymaga: `piper-tts`, `soundfile`, `numpy`, `scipy` oraz modelu głosu danego języka
(np. z huggingface.co/rhasspy/piper-voices). Komplet wkompilowany (domyślny, EN) idzie do nagłówka
C, a paczki — do plików `.bin`:

```
# Angielski = komplet wkompilowany (nagłówek) oraz paczka do „naprawy" po skasowaniu z FFat:
python tools/gen_station_numbers.py en_US-lessac-medium.onnx --lang en \
    --header radio/station_numbers.h --pack firmware/numbers/numbers-en.bin

# Polski i kolejne języki = tylko paczka do pobrania:
python tools/gen_station_numbers.py pl_PL-gosia-medium.onnx --lang pl \
    --pack firmware/numbers/numbers-pl.bin
```

Format paczki (little-endian): `"SNP1"`, format (u16=1), count (u16), count×{len (u32), ms (u16)},
dalej count nagrań MP3 po kolei. Parsuje go `radio/numbers.cpp` (musi zgadzać się
`numbers::PACK_FORMAT`).

Za nagraniami numerów jest dodatek z nagraniem „zero”: `"ZERO"`, len (u32), ms (u16), nagranie MP3.
Radio mówi nim liczby cyfra po cyfrze (ostatnią liczbę adresu IP po konfiguracji przez Bluetooth);
na FFat to plik `/n/<lang>/0.mp3`. Wersje radia sprzed dodatku czytają z paczki tylko count nagrań,
więc dla nich nic się nie zmienia.

Nagrania są w repozytorium, a każda synteza tego samego tekstu daje inne bajty. Żeby dograć coś do
istniejącego kompletu bez ruszania reszty, dodaj `--keep`: generator bierze wtedy nagrania z paczki
podanej w `--pack` bajt w bajt i syntezuje tylko brakujące.

Po regeneracji zbuduj radio (`arduino-cli compile --profile audio-board radio`) i zrób wydanie —
workflow wgra paczki i `numbers.tsv`, a radio pokaże nowe języki po „Znajdź więcej języków".
