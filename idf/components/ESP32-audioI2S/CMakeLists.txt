# Same version as radio/sketch.yaml
include(${CMAKE_CURRENT_LIST_DIR}/../arduino_lib.cmake)
arduino_library_fetch(https://github.com/schreibfaul1/ESP32-audioI2S.git 4.0.0 490ff729eca344f06581f3e9bda9cfba948fd5a1)
idf_component_register(SRCS ${lib_sources} INCLUDE_DIRS ${lib_src} REQUIRES arduino-esp32 esp-dsp wear_levelling fatfs)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-error -w)
