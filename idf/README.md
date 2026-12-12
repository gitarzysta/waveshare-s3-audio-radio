# ESP-IDF build of the radio

The same sketch as in [../radio](../radio), built with ESP-IDF instead of arduino-cli. The Arduino
core is used as an IDF component, so the sources are not changed. What the IDF build adds is
control over settings that the prebuilt Arduino core fixes, see the end of
[sdkconfig.defaults](sdkconfig.defaults) (TCP receive window, TLS memory in PSRAM).

The partition layout, the settings in NVS and the files on FFat are the same in both builds,
so they can be flashed over each other and updated by OTA without losing settings.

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
