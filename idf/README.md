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

Workflows in `.github/workflows/`: `idf-build.yml` builds on Linux on every change to `idf/`
or `radio/`; `idf-build-windows.yml` runs the Windows script when the script or
`tools/ino2cpp.py` changes, or when started by hand; `release.yml` builds the releases from
here; `arduino-build.yml` checks that the sketch still compiles with arduino-cli. The versions of the core and the libraries are repeated here from
`radio/sketch.yaml` (`main/idf_component.yml`, `components/*/CMakeLists.txt`, and the core's
own settings at the top of `sdkconfig.defaults`); they have to be changed together.
`tools/check_builds.py` compares the versions and the partition table and runs in these
workflows, so a change made in one place only fails the build. The core's settings in
`sdkconfig.defaults` are not checked by it.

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
