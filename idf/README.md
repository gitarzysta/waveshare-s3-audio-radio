# ESP-IDF build of the radio

The same sketch as in [../radio](../radio), built with ESP-IDF instead of arduino-cli. The Arduino
core is used as an IDF component, so the sources are not changed. What the IDF build adds is
control over settings that the prebuilt Arduino core fixes, see the end of
[sdkconfig.defaults](sdkconfig.defaults) (TCP receive window, TLS memory in PSRAM).

The partition layout, the settings in NVS and the files on FFat are the same in both builds,
so they can be flashed over each other without losing settings.

**Updates over the network.** The releases are arduino-cli images, and the updater in the
sketch knows only those. An IDF image calls itself `<last release>+idf` (for example
`1.5.0+idf`); the updater ignores what follows the `+`, so it shows this image as up to date
with that release. When the next release comes it offers it, and installing it replaces the
IDF build with the arduino-cli one (settings stay). To get back, flash the IDF image by cable.

The sketch learns that it runs on this build from `RADIO_IDF_BUILD`: update and language
checks then do not pause the radio, because a second TLS connection fits next to the stream.

## Audio engine

By default the IDF build does not use the ESP32-audioI2S library. `components/radio_player`
has a class `Audio` with the part of the library's interface that the sketch uses (methods,
events, the `audio_process_i2s()` hook), so `radio/` compiles against either.

- Streams: its own small HTTP client on `esp_tls` (ICY status line, chunked bodies,
  redirects, `.m3u`/`.pls`), with a VLC User-Agent on every request. Station certificates are
  checked against the built-in bundle; a station that fails the check is still played, and
  the log says so.
- HLS: its own playlist reader; packed AAC and TS segments, titles from `#EXTINF` where the
  station gives them. Segments in fMP4 (`#EXT-X-MAP`) are not supported.
- Decoding: Espressif's `esp_audio_codec` (MP3, AAC and HE-AAC, also in TS and M4A, Opus,
  Vorbis and FLAC in Ogg, FLAC, WAV; the other codecs of that library are switched off in
  `sdkconfig.defaults`). Then conversion to 48 kHz, the three tone bands, the library's volume
  curve, level meter and spectrum with the library's scales, and 32-bit I2S as before.
- Two tasks: `audio_net` (core 0) reads into a 640 KB buffer in PSRAM, `audio_dec` (core 1,
  24 KB stack) decodes and writes to I2S. A lossless stream starts with a 300 KB reserve, and
  after the buffer runs dry the engine collects about 3 s of the stream before it goes on.
- "slow stream" is reported from measured holes in the sound, not from the buffer level. The
  Status tab shows their count from the engine (the sketch sees `RADIO_PLAYER_ENGINE`),
  because the sketch's own stall counter cannot see the decoder task.

To build with the library instead, as in the arduino-cli build:

```
AUDIO_ENGINE=library idf.py -C idf build        # Windows: .\scripts\build-radio-idf.ps1 -Library
```

Switching between the two needs a clean build folder (`idf.py -C idf fullclean`).

## Build

ESP-IDF 5.5.5 (the version Arduino core 3.3.12 is built with). Linux and macOS:

```
. ~/esp/esp-idf-v5.5.5/export.sh
idf.py -C idf build
```

Windows (PowerShell). ESP-IDF does not build from a path with a space, so the script mirrors
`idf/`, `radio/` and `tools/` to `C:\esp\work\radio-idf`, builds there and puts the image in
`firmware\radio-idf-app.bin`:

```
.\scripts\build-radio-idf.ps1            # -Flash writes the program to COM8, keeping settings
```

The workflow `.github/workflows/idf-build.yml` builds both ways on every change to `idf/` or
`radio/`. The versions of the core and the libraries are repeated here from
`radio/sketch.yaml` (`main/idf_component.yml`, `components/*/CMakeLists.txt`, and the core's
own settings at the top of `sdkconfig.defaults`); they have to be changed together.

The first build downloads the Arduino core (component manager) and clones the Arduino
libraries at the tags from `radio/sketch.yaml` into `components/<library>/<tag>`, checking
the commit each tag points to.
`tools/ino2cpp.py` turns `radio.ino` into C++ (include of `Arduino.h`, function prototypes),
as arduino-cli does.

## Flash

Only the program, keeping the bootloader, settings and files (works over a radio flashed with
the arduino-cli build or a release):

```
python -m esptool --chip esp32s3 -p PORT erase_region 0xe000 0x2000
python -m esptool --chip esp32s3 -p PORT write_flash 0x10000 idf/build/radio.bin
```

Erasing `otadata` makes the bootloader start the first program slot. `idf/build/radio.bin` is
also the file for an OTA update.
