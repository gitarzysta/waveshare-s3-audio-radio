# ESP-IDF build of the radio

The same sketch as in [../radio](../radio), built with ESP-IDF instead of arduino-cli. The Arduino
core is used as an IDF component, so the sources are not changed. What the IDF build adds is
control over settings that the prebuilt Arduino core fixes, see the end of
[sdkconfig.defaults](sdkconfig.defaults) (TCP receive window, TLS memory in PSRAM).

The partition layout, the settings in NVS and the files on FFat are the same in both builds,
so they can be flashed over each other and updated by OTA without losing settings.

## Audio engine

By default the IDF build does not use the ESP32-audioI2S library. `components/radio_player`
has a class `Audio` with the part of the library's interface that the sketch uses (methods,
events, the `audio_process_i2s()` hook), so `radio/` compiles against either unchanged.

- Streams: its own small HTTP client on `esp_tls` (ICY status line, chunked bodies,
  redirects, `.m3u`/`.pls`), with a VLC User-Agent on every request.
- HLS: its own playlist reader; packed AAC segments and TS segments (unpacked to ADTS), titles
  from `#EXTINF` where the station gives them.
- Decoding: Espressif's `esp_audio_codec` (MP3, AAC and HE-AAC, Opus and Vorbis and FLAC in
  Ogg, FLAC, WAV), then conversion to 48 kHz, the three tone bands, the library's volume curve,
  level meter and spectrum with the library's scales, and 32-bit I2S as before.
- Two tasks: `audio_net` (core 0) reads into a 640 KB buffer in PSRAM, `audio_dec` (core 1,
  24 KB stack) decodes and writes to I2S. "slow stream" is reported from measured holes in
  the sound, not from the buffer level.

To build with the library instead, as in the arduino-cli build:

```
AUDIO_ENGINE=library idf.py -C idf build
```

Switching between the two needs a clean build folder (`idf.py -C idf fullclean`).

## Build

ESP-IDF 5.5.5 (the version Arduino core 3.3.12 is built with):

```
. ~/esp/esp-idf-v5.5.5/export.sh
idf.py -C idf build
```

The first build downloads the Arduino core (component manager) and clones the two Arduino
libraries at the versions pinned in `radio/sketch.yaml` into `components/<library>/<tag>`.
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
