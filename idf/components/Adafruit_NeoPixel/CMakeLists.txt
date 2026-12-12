# Same version as radio/sketch.yaml
include(${CMAKE_CURRENT_LIST_DIR}/../arduino_lib.cmake)
arduino_library_fetch(https://github.com/adafruit/Adafruit_NeoPixel.git 1.15.5)
idf_component_register(SRCS ${lib_sources} INCLUDE_DIRS ${lib_src} REQUIRES arduino-esp32 esp_driver_rmt)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-error -w)
