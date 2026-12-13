// Audio engine of the ESP-IDF build. It replaces the ESP32-audioI2S library and keeps the part
// of its interface that the sketch uses (class, method and event names), so radio/ compiles
// against either of them unchanged.
//
// Network streams (HTTP/HTTPS, ICY, playlists, HLS) and files are decoded with Espressif's
// esp_audio_codec, converted to 48 kHz stereo and written to I2S0 as 32-bit samples.
#pragma once

#include <Arduino.h>
#include <FS.h>
#include <functional>
#include <vector>

#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define RADIO_PLAYER_ENGINE 1  // lets the sketch tell this engine from the library

class Audio {
  public:
    typedef enum {
        evt_info = 0,
        evt_id3data,
        evt_eof,
        evt_name,
        evt_icydescription,
        evt_streamtitle,
        evt_bitrate,
        evt_icyurl,
        evt_icylogo,
        evt_genre,
        evt_lasthost,
        evt_image,
        evt_lyrics,
        evt_log,
        evt_vu,
        evt_spectrum,
    } event_t;

    typedef struct _msg {
        const char*           msg = nullptr;
        const char*           s = nullptr;  // event name
        event_t               e = (event_t)0;
        int32_t               i2s_num = 0;
        int32_t               arg1 = 0;
        int32_t               arg2 = 0;
        std::vector<uint32_t> vec1 = {};  // evt_vu: left, right, peak left, peak right; evt_spectrum: 15 bands
        std::vector<uint32_t> vec2 = {};  // evt_spectrum: band peaks
    } msg_t;

    inline static std::function<void(msg_t i)> audio_info_callback;

    typedef enum : uint32_t { SR_ORIGIN = 0, SR_44100 = 44100, SR_48000 = 48000 } OutputSR_t;

    struct {
        bool VU_LEVEL = false;  // send evt_vu every 50 ms
        bool SPECTRUM = false;  // send evt_spectrum every 50 ms
    } settings;

    Audio();

    bool        setPinout(uint8_t BCLK, uint8_t LRC, uint8_t DOUT, int8_t MCLK = -1);
    void        setOutputSampleRate(OutputSR_t sr);  // the output is always 48 kHz
    bool        connecttohost(const char* host, const char* user = nullptr, const char* pwd = nullptr);
    bool        connecttoFS(fs::FS& fs, const char* path, int32_t fileStartTime = -1);
    uint32_t    stopSong();
    void        setVolume(uint8_t vol, uint8_t curve = 0);  // 0..21
    void        setTone(float gainLowPass, float gainBandPass, float gainHighPass);  // dB
    void        loop();
    bool        isRunning();
    const char* getCodecname();
    uint32_t    getBitRate();
    uint32_t    getSampleRate();
    uint8_t     getChannels();
    uint8_t     getBitsPerSample();
    uint32_t    inBufferFilled();
    uint32_t    inBufferFree();

    // Only in this engine (the sketch checks RADIO_PLAYER_ENGINE): holes in the sound since
    // start, measured at the output. One count is one "slow stream" report.
    uint32_t    outputGaps();
    uint32_t    outputGapMs();

  private:
    // The sketch's decoder_task.cpp restarts the library's decoder task on a larger stack through
    // these private members. This engine has its own tasks with their own stacks, so here they
    // only exist to keep that file compiling: the task it starts ends at once.
    void        stopAudioTask() {}
    static void audioTaskWrapper(void*) { vTaskDelete(nullptr); }
    bool         m_f_audioTaskIsRunning = false;
    TaskHandle_t m_audioTaskHandle = nullptr;
    uint8_t      m_audioTaskCoreId = 1;
};

// Called with every block of output samples (32-bit, interleaved stereo, after volume) before
// it goes to I2S. validSamples counts single samples, not frames.
void audio_process_i2s(int32_t* outBuff, int16_t validSamples, bool* continueI2S);
