set(sketch ${CMAKE_CURRENT_LIST_DIR}/../../radio)
file(GLOB sketch_sources ${sketch}/*.cpp)
set(ino_cpp ${CMAKE_CURRENT_BINARY_DIR}/radio.ino.cpp)

idf_component_register(
    SRCS ${sketch_sources} ${ino_cpp}
    INCLUDE_DIRS ${sketch}
    REQUIRES arduino-esp32 ESP32-audioI2S Adafruit_NeoPixel
             wear_levelling fatfs app_update esp_driver_i2s esp_driver_gpio nvs_flash esp_wifi espcoredump lwip
             network_provisioning protocomm bt)

# lwIP calls radio_tcp_inpacket() (radio/linkstats.cpp) for every received TCP segment; the hook
# is declared in linkstats_hook.h, which only lwIP's own sources need to see.
idf_component_get_property(lwip lwip COMPONENT_LIB)
target_compile_definitions(${lwip} PRIVATE "ESP_IDF_LWIP_HOOK_FILENAME=\"linkstats_hook.h\"")
target_include_directories(${lwip} PRIVATE ${CMAKE_CURRENT_LIST_DIR})

# Every esp_wifi_set_storage() call goes through radio/bleprov.cpp, which answers with RAM storage:
# the provisioning manager would otherwise switch the Wi-Fi driver to saving the network in flash.
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_wifi_set_storage")

# arduino-cli turns the .ino into C++ by adding the Arduino include and function prototypes;
# tools/ino2cpp.py does the same here.
add_custom_command(
    OUTPUT ${ino_cpp}
    COMMAND ${PYTHON} ${CMAKE_CURRENT_LIST_DIR}/../../tools/ino2cpp.py ${sketch}/radio.ino ${ino_cpp}
    DEPENDS ${sketch}/radio.ino ${CMAKE_CURRENT_LIST_DIR}/../../tools/ino2cpp.py
    VERBATIM)

# The page, the dictionaries and the time zone table go into the program gzipped: radio/web_gz.h,
# written by tools/gen_web_gz.py before the sketch is compiled (not kept in git). It goes into the
# sketch folder, next to the sources that include it, so arduino-cli uses the same file.
file(GLOB web_sources ${sketch}/web_page.h ${sketch}/i18n_*.h ${sketch}/timezones.h)
add_custom_command(
    OUTPUT ${sketch}/web_gz.h
    COMMAND ${PYTHON} ${CMAKE_CURRENT_LIST_DIR}/../../tools/gen_web_gz.py
    DEPENDS ${web_sources} ${CMAKE_CURRENT_LIST_DIR}/../../tools/gen_web_gz.py
    VERBATIM)
add_custom_target(radio_web_gz DEPENDS ${sketch}/web_gz.h)
add_dependencies(${COMPONENT_LIB} radio_web_gz)

# The version shown in the Status tab and compared by the updater: the last release tag plus
# "+idf". The updater ignores what follows the "+", so it sees this image as that release and
# offers the next one when it comes (which is then an arduino-cli image). Without git and
# without RADIO_VERSION in the environment: "dev".
execute_process(COMMAND git describe --tags --abbrev=0 --match "v[0-9]*"
    WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR} OUTPUT_VARIABLE radio_tag
    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE radio_tag_result)
if(NOT "$ENV{RADIO_VERSION}" STREQUAL "")
    set(radio_version "$ENV{RADIO_VERSION}")  # given from outside (scripts/build-radio-idf.ps1)
elseif(radio_tag_result EQUAL 0 AND radio_tag MATCHES "^v([0-9]+\\.[0-9]+\\.[0-9]+)$")
    set(radio_version "${CMAKE_MATCH_1}+idf")
else()
    set(radio_version "dev")
endif()
message(STATUS "Radio firmware version: ${radio_version}")
target_compile_definitions(${COMPONENT_LIB} PRIVATE "FW_VERSION=\"${radio_version}\"")

# Reproducible builds: ESP-IDF replaces the paths of the project and its components in the debug
# information and in __FILE__, but the sketch lives outside the project folder (../radio).
if(CONFIG_APP_REPRODUCIBLE_BUILD)
    get_filename_component(repo_root ${CMAKE_CURRENT_LIST_DIR}/../.. ABSOLUTE)
    target_compile_options(${COMPONENT_LIB} PRIVATE
        -fdebug-prefix-map=${repo_root}=/RADIO_REPO -fmacro-prefix-map=${repo_root}=.)
endif()

# The sketch is written against arduino-cli's default warning level
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-error -w)
