# Same version as radio/sketch.yaml
include(${CMAKE_CURRENT_LIST_DIR}/../arduino_lib.cmake)
arduino_library_fetch(https://github.com/schreibfaul1/ESP32-audioI2S.git 4.0.0 490ff729eca344f06581f3e9bda9cfba948fd5a1)
idf_component_register(SRCS ${lib_sources} INCLUDE_DIRS ${lib_src} REQUIRES arduino-esp32 esp-dsp wear_levelling fatfs)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-error -w)
# Link-time optimisation for the audio library. mp3_decoder.cpp stays out: it gets slower with it.
target_compile_options(${COMPONENT_LIB} PRIVATE -flto=auto -ffat-lto-objects)
set_source_files_properties(${lib_src}/mp3_decoder/mp3_decoder.cpp PROPERTIES COMPILE_OPTIONS "-fno-lto")
# ESP-IDF links with -fno-lto, and the linker then never loads the LTO plugin.
idf_build_get_property(link_options LINK_OPTIONS)
list(REMOVE_ITEM link_options "-fno-lto")
idf_build_set_property(LINK_OPTIONS "${link_options}")
idf_build_set_property(LINK_OPTIONS "-flto=auto" APPEND)
