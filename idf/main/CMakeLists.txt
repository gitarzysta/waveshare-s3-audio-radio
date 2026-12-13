set(sketch ${CMAKE_CURRENT_LIST_DIR}/../../radio)
file(GLOB sketch_sources ${sketch}/*.cpp)
set(ino_cpp ${CMAKE_CURRENT_BINARY_DIR}/radio.ino.cpp)

if("$ENV{AUDIO_ENGINE}" STREQUAL "library")
    set(audio_engine ESP32-audioI2S)
else()
    set(audio_engine radio_player)
endif()

idf_component_register(
    SRCS ${sketch_sources} ${ino_cpp}
    INCLUDE_DIRS ${sketch}
    REQUIRES arduino-esp32 ${audio_engine} Adafruit_NeoPixel
             wear_levelling fatfs app_update esp_driver_i2s esp_driver_gpio nvs_flash esp_wifi espcoredump)

# arduino-cli turns the .ino into C++ by adding the Arduino include and function prototypes;
# tools/ino2cpp.py does the same here.
add_custom_command(
    OUTPUT ${ino_cpp}
    COMMAND ${PYTHON} ${CMAKE_CURRENT_LIST_DIR}/../../tools/ino2cpp.py ${sketch}/radio.ino ${ino_cpp}
    DEPENDS ${sketch}/radio.ino ${CMAKE_CURRENT_LIST_DIR}/../../tools/ino2cpp.py
    VERBATIM)

# The sketch is written against arduino-cli's default warning level
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-error -w)
