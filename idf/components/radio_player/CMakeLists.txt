idf_component_register(SRCS "Audio.cpp" INCLUDE_DIRS "."
    REQUIRES arduino-esp32
    PRIV_REQUIRES esp_audio_codec esp_audio_effects esp-dsp esp-tls mbedtls esp_driver_i2s esp_timer fatfs)

