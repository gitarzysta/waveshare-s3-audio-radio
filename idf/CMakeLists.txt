# Radio built as an ESP-IDF project, with the Arduino core as a component.
# The sources are the sketch in ../radio, unchanged; see README.md here.
#   . ~/esp/esp-idf-v5.5.5/export.sh && idf.py -C idf build
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# Board options of the arduino-cli profile: USBMode=hwcdc, CDCOnBoot=cdc, PSRAM=opi, DebugLevel=none
# RADIO_IDF_BUILD tells the sketch that it runs on this build (TLS buffers in PSRAM, own core layout).
foreach(def ARDUINO_USB_MODE=1 ARDUINO_USB_CDC_ON_BOOT=1 BOARD_HAS_PSRAM CORE_DEBUG_LEVEL=0 RADIO_IDF_BUILD=1)
    idf_build_set_property(COMPILE_DEFINITIONS ${def} APPEND)
endforeach()
# The version in the image header: the release's version when it is given from outside. The
# default, `git describe`, depends on which tags the checkout has and on whether a tag for this
# commit exists yet, so the same commit would give different images.
if(NOT "$ENV{RADIO_VERSION}" STREQUAL "")
    set(PROJECT_VER "$ENV{RADIO_VERSION}")
endif()
project(radio)
