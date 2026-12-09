#include "decoder_task.h"

namespace {

constexpr uint32_t DECODER_STACK = 8192;  // B; Opus 192 kb/s zajął 3708 B (stos biblioteki: 3700 B)
template <typename Tag, typename Tag::type M>
struct AudioPrivate {
  friend typename Tag::type get(Tag) { return M; }
};
struct AudioStopTask { typedef void (Audio::*type)(); friend type get(AudioStopTask); };
struct AudioTaskFn { typedef void (*type)(void*); friend type get(AudioTaskFn); };
struct AudioTaskRunning { typedef bool Audio::*type; friend type get(AudioTaskRunning); };
struct AudioTaskHandle { typedef TaskHandle_t Audio::*type; friend type get(AudioTaskHandle); };
struct AudioTaskCore { typedef uint8_t Audio::*type; friend type get(AudioTaskCore); };
struct AudioAltAgent { typedef bool Audio::*type; friend type get(AudioAltAgent); };
template struct AudioPrivate<AudioStopTask, &Audio::stopAudioTask>;
template struct AudioPrivate<AudioTaskFn, &Audio::audioTaskWrapper>;
template struct AudioPrivate<AudioTaskRunning, &Audio::m_f_audioTaskIsRunning>;
template struct AudioPrivate<AudioTaskHandle, &Audio::m_audioTaskHandle>;
template struct AudioPrivate<AudioTaskCore, &Audio::m_audioTaskCoreId>;
template struct AudioPrivate<AudioAltAgent, &Audio::m_f_alternative_user_agent>;

}  // namespace

bool enlargeDecoderStack(Audio& audio) {
  (audio.*get(AudioStopTask()))();
  audio.*get(AudioTaskRunning()) = true;
  TaskHandle_t h = nullptr;
  // Priorytet 2 i rdzeń jak w bibliotece (startAudioTask).
  if (xTaskCreatePinnedToCore(get(AudioTaskFn()), "PeriodicTask", DECODER_STACK, &audio, 2, &h,
                              audio.*get(AudioTaskCore())) != pdPASS) {
    audio.*get(AudioTaskRunning()) = false;
    return false;
  }
  audio.*get(AudioTaskHandle()) = h;
  return true;
}

void useVlcUserAgent(Audio& audio) { audio.*get(AudioAltAgent()) = true; }
