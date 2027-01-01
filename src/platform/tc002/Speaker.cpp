#include "platform/Speaker.h"

#include <dlfcn.h>

#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <thread>

#include "globals.h"
#include "utilities/Common.h"

// The speaker plays through the processor maker's library, which is part of the clock's system. There is
// no header for it here, so this has the layout of what it takes.
namespace {
static const int RATE = 48000;
static const int SAMPLES = 480;  // in one piece, 10 ms
static const int VOLUME_DB = -10;
static const int AMPLITUDE = 6000;
static const float PAUSE_SHARE = 0.3f;  // As on the TC001.
static const int ERROR_FULL = static_cast<int>(0xA005200D);

struct AudioLibrary {
    int (*systemInit)();
    int (*setAttributes)(int device, const uint32_t* attributes);
    int (*enable)(int device);
    int (*disable)(int device);
    int (*enableChannel)(int device, int channel);
    int (*disableChannel)(int device, int channel);
    int (*setVolume)(int device, int channel, int db, int fading);
    int (*setMute)(int device, int channel, int muted);
    int (*sendFrame)(int device, int channel, void* frame, int timeoutMs);
    int (*queryChannel)(int device, int channel, uint32_t* status);
};

struct alignas(8) AudioFrame {
    uint8_t bytes[288] = {};

    AudioFrame(const int16_t* samples, uint32_t size) {
        memcpy(bytes + 8, &samples, sizeof(samples));
        memcpy(bytes + 84, &size, sizeof(size));
    }
};

std::mutex mutex;
std::condition_variable changed;
Melody wanted;
uint32_t wantedNumber = 0;  // Goes up with every melody, also when it is the same one again.
bool playing = false;

// A function of the loaded libraries, or nullptr, which `missing` counts.
void* functionNamed(const char* name, int& missing) {
    void* function = dlsym(RTLD_DEFAULT, name);
    if (function == nullptr) {
        missing++;
    }
    return function;
}

bool load(AudioLibrary& audio) {
    void* library = nullptr;
    for (const char* name :
         {"liblog.so", "libcam_os_wrapper.so", "libmi_common.so", "libmi_sys.so", "libmi_ao.so"}) {
        library = dlopen(name, RTLD_LAZY | RTLD_GLOBAL);
        if (library == nullptr) {
            DEBUG_PRINTF("No sound: %s", dlerror());
            return false;
        }
    }
    // Each function of the library, with the type that the field has for it.
    int missing = 0;
    audio.systemInit =
        reinterpret_cast<decltype(audio.systemInit)>(functionNamed("MI_SYS_Init", missing));
    audio.setAttributes =
        reinterpret_cast<decltype(audio.setAttributes)>(functionNamed("MI_AO_SetPubAttr", missing));
    audio.enable = reinterpret_cast<decltype(audio.enable)>(functionNamed("MI_AO_Enable", missing));
    audio.disable = reinterpret_cast<decltype(audio.disable)>(functionNamed("MI_AO_Disable", missing));
    audio.enableChannel =
        reinterpret_cast<decltype(audio.enableChannel)>(functionNamed("MI_AO_EnableChn", missing));
    audio.disableChannel =
        reinterpret_cast<decltype(audio.disableChannel)>(functionNamed("MI_AO_DisableChn", missing));
    audio.setVolume =
        reinterpret_cast<decltype(audio.setVolume)>(functionNamed("MI_AO_SetVolume", missing));
    audio.setMute = reinterpret_cast<decltype(audio.setMute)>(functionNamed("MI_AO_SetMute", missing));
    audio.sendFrame =
        reinterpret_cast<decltype(audio.sendFrame)>(functionNamed("MI_AO_SendFrame", missing));
    audio.queryChannel =
        reinterpret_cast<decltype(audio.queryChannel)>(functionNamed("MI_AO_QueryChnStat", missing));
    return missing == 0 && audio.systemInit() == 0;
}

bool start(const AudioLibrary& audio) {
    uint32_t attributes[13] = {};
    attributes[0] = RATE;
    attributes[4] = 4;     // buffers
    attributes[5] = 1024;  // samples in each
    attributes[7] = 1;     // channel
    return audio.setAttributes(0, attributes) == 0 && audio.enable(0) == 0 &&
           audio.enableChannel(0, 0) == 0 && audio.setVolume(0, 0, VOLUME_DB, 0) == 0 &&
           audio.setMute(0, 0, 0) == 0;
}

bool isWanted(uint32_t number) {
    std::lock_guard<std::mutex> lock(mutex);
    return wantedNumber == number;
}

// Hands over samples one by one, and sends them in pieces.
class Output {
public:
    Output(const AudioLibrary& audio, uint32_t number) : audio(audio), number(number) {}

    // False when the sound fails or another melody is wanted.
    bool add(int16_t sample) {
        samples[count++] = sample;
        if (count < SAMPLES) {
            return true;
        }
        count = 0;
        AudioFrame frame(samples, sizeof(samples));
        int result;
        while ((result = audio.sendFrame(0, 0, &frame, 50)) == ERROR_FULL) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return result == 0 && isWanted(number);
    }
    bool silence(int length) {
        for (int i = 0; i < length; i++) {
            if (!add(0)) {
                return false;
            }
        }
        return true;
    }

private:
    const AudioLibrary& audio;
    uint32_t number;
    int16_t samples[SAMPLES] = {};
    int count = 0;
};

// A tone with its first overtones, which a small speaker plays better than the low tone itself, and that
// starts and ends softly, without a click.
bool playNote(Output& output, const Note& note) {
    int length = note.milliseconds * (RATE / 1000);
    int ramp = min(length / 4, RATE / 200);
    if (note.frequency > 0) {
        float step = 2 * static_cast<float>(M_PI) * note.frequency / RATE;
        float phase = 0;
        for (int i = 0; i < length; i++) {
            float edge = ramp > 0 ? min(1.0f, static_cast<float>(min(i, length - 1 - i)) / ramp) : 1;
            float wave =
                0.65f * std::sin(phase) + 0.25f * std::sin(2 * phase) + 0.1f * std::sin(3 * phase);
            if (!output.add(static_cast<int16_t>(AMPLITUDE * edge * wave))) {
                return false;
            }
            phase = std::fmod(phase + step, 2 * static_cast<float>(M_PI));
        }
    } else if (!output.silence(length)) {
        return false;
    }
    return output.silence(static_cast<int>(static_cast<float>(length) * PAUSE_SHARE));
}

void playMelodies() {
    AudioLibrary audio;
    bool works = load(audio);
    uint32_t done = 0;
    while (true) {
        Melody melody;
        {
            std::unique_lock<std::mutex> lock(mutex);
            if (wantedNumber == done) {
                playing = false;
                while (wantedNumber == done) {
                    changed.wait(lock);
                }
            }
            done = wantedNumber;
            melody = wanted;
        }
        if (!works || melody.empty()) {
            continue;
        }
        if (start(audio)) {
            Output output(audio, done);
            bool going = true;
            for (size_t i = 0; i < melody.size() && going; i++) {
                going = playNote(output, melody[i]);
            }
            // Fills the last piece, and waits until the sound has been heard.
            going = going && output.silence(SAMPLES);
            uint32_t status[3] = {};
            for (int i = 0; i < 50 && going && audio.queryChannel(0, 0, status) == 0 && status[2] > 0;
                 i++) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        } else {
            DEBUG_PRINTLN("The speaker could not be started");
        }
        audio.disableChannel(0, 0);
        audio.disable(0);
    }
}
}  // namespace

void Speaker::setup() { std::thread(playMelodies).detach(); }

void Speaker::play(const Melody& melody) {
    std::lock_guard<std::mutex> lock(mutex);
    wanted = melody;
    wantedNumber++;
    playing = !melody.empty();
    changed.notify_one();
}

bool Speaker::isPlaying() {
    std::lock_guard<std::mutex> lock(mutex);
    return playing;
}
