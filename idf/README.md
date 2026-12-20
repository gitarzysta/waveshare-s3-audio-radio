# ESP-IDF build of the radio

The same sketch as in [../radio](../radio), built with ESP-IDF instead of arduino-cli. The Arduino
core is used as an IDF component, so the sources are not changed. What the IDF build adds is
control over settings that the prebuilt Arduino core fixes, see the end of
[sdkconfig.defaults](sdkconfig.defaults) (TCP receive window, TLS memory in PSRAM).

The partition layout, the settings in NVS and the files on FFat are the same in both builds,
so they can be flashed over each other without losing settings.

**Releases and updates over the network.** The releases are built from here
([release.yml](../.github/workflows/release.yml)), with the release's version. A build made by
hand calls itself `<last release>+idf` (for example `1.5.0+idf`); the updater ignores what
follows the `+`, so it shows that image as up to date with the release and offers the next one
when it comes. Releases up to 1.5.0 were arduino-cli images; updating between the two kinds
works in both directions and keeps the settings, because the partition layout is the same.

The sketch learns that it runs on this build from `RADIO_IDF_BUILD`, and then:

- core 1 is left to the sound: the library's decoder task is moved there, and the sketch's
  audio task (stream reading) and `loop()` with the web server run on core 0 with Wi-Fi
  (`CONFIG_ARDUINO_RUN_CORE0`). The decoder needs most of a core on its own (measured: 64% for
  MP3 320 kb/s, 86% for HE-AAC), so nothing else is put next to it;
- update and language checks do not pause the radio: the second TLS connection fits in memory,
  and its handshake no longer shares a core with the decoder. With both on core 0 a check during
  a 320 kb/s station kept that core busy for over 5 s and the task watchdog restarted the radio.

## Memory protection

The build switches on the chip's memory protection (`CONFIG_ESP_SYSTEM_MEMPROT`, with the lock
`CONFIG_ESP_SYSTEM_MEMPROT_PMS_LOCK`; ESP-IDF 5.5 called them `CONFIG_ESP_SYSTEM_MEMPROT_FEATURE` and
`CONFIG_ESP_SYSTEM_MEMPROT_FEATURE_LOCK`): the part of internal RAM that holds program code can be read and executed but not written,
and the data part cannot be executed. The setting is locked until the next restart. A fault in the
network stack or in a decoder can then no longer be turned into running code by writing it into
memory; the radio restarts instead. The protection covers internal RAM, not PSRAM.

ESP-IDF (5.5 and 6.1) has no message of its own for this on the ESP32-S3, so a violation is reported as a
cache error. A write to program memory and an attempt to run data both look like this, followed by
the register dump, the backtrace, the core dump and a restart:

```
Guru Meditation Error: Core  / panic'ed (Cache error).
Cache disabled but cached memory region accessed
```

For a write, `PC` is the instruction that wrote and the address is in the registers.

## Build

ESP-IDF 6.1.1 (the version Arduino core 4.0.0 is built with). Linux and macOS:

```
. ~/esp/esp-idf-v6.1.1/export.sh
idf.py -C idf build
```

Windows (PowerShell). ESP-IDF does not build from a path with a space, so the script mirrors
`idf/`, `radio/` and `tools/` to `C:\esp\work\radio-idf`, builds there and puts the image in
`firmware\radio-idf-app.bin`:

```
.\scripts\build-radio-idf.ps1            # -Flash writes the program to COM8, keeping settings
```

The workflow `.github/workflows/idf-build.yml` builds on Linux on every change to `idf/` or
`radio/`; `idf-build-windows.yml` runs the Windows script when the script changes, or when
started by hand. The versions of the core and the libraries are repeated here from
`radio/sketch.yaml` (`main/idf_component.yml`, `components/*/CMakeLists.txt`, and the core's
own settings at the top of `sdkconfig.defaults`); they have to be changed together.

The first build downloads the Arduino core (component manager) and clones the Arduino
libraries at the tags from `radio/sketch.yaml` into `components/<library>/<tag>`, checking
the commit each tag points to.
Files `components/<library>/patches/*.patch` are then applied to the clone, in name order: fixes
that the pinned release does not have. The arduino-cli build takes the library without them.
`tools/ino2cpp.py` turns `radio.ino` into C++ (include of `Arduino.h`, function prototypes),
as arduino-cli does.

## Reproducing a release

A release can be rebuilt from its tag, and the result is the same file byte for byte, so
anyone can check that `radio-app.bin` of a release was made from the sources of that tag.
With Docker, in a fresh clone (replace both version numbers):

```
git checkout v1.6.0
SOURCE_DATE_EPOCH=$(git log -1 --format=%ct)
docker run --rm -v "$PWD":/project -w /project -e RADIO_VERSION=1.6.0 -e SOURCE_DATE_EPOCH="$SOURCE_DATE_EPOCH" \
  IMAGE bash -c 'git config --global --add safe.directory "*" && idf.py -C idf build'
sha256sum idf/build/radio.bin      # the "app" sha256 in the release's firmware.json
```

`IMAGE` is the container image named in [release.yml](../.github/workflows/release.yml), with
its digest. What makes the build repeatable:

- the container image is pinned by digest, so the compiler and ESP-IDF are the same;
- `dependencies.lock` is committed, so the component manager takes the same Arduino core and
  the same components it depends on; the Arduino libraries are cloned at pinned commits;
- `CONFIG_APP_REPRODUCIBLE_BUILD` keeps the build time and the build folder out of the image;
- `SOURCE_DATE_EPOCH` (the commit's time) stands in for the clock in `__DATE__` and `__TIME__`;
- the version comes only from `RADIO_VERSION`, not from the tags of the checkout, and the
  workflow changes no file of the repository before it builds.

This holds from the first release after these settings were added; 1.5.2 and older were built
without them. After a change of the core's version or of `main/idf_component.yml`, build once
and commit the new `dependencies.lock`.

## Flash

Only the program, keeping the bootloader, settings and files (works over a radio flashed with
the arduino-cli build or a release):

```
python -m esptool --chip esp32s3 -p PORT erase-region 0xe000 0x2000
python -m esptool --chip esp32s3 -p PORT write-flash 0x10000 idf/build/radio.bin
```

Erasing `otadata` makes the bootloader start the first program slot. `idf/build/radio.bin` is
also the file for an OTA update.
