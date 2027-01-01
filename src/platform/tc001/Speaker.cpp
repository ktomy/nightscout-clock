#include "platform/Speaker.h"

#include <Arduino.h>
#include <esp_timer.h>

#include <mutex>

#include "Pins.h"

// Each note is a tone from the LED PWM peripheral, and a timer moves the melody on.
static const int PWM_CHANNEL = 1;
static const int PWM_BITS = 10;
static const int PWM_START_FREQUENCY = 2000;
// After each note, this share of its length in silence sets it off from the next one.
static const float PAUSE_SHARE = 0.3f;

static std::mutex mutex;
static esp_timer_handle_t timer = nullptr;
static Melody current;
static size_t nextNote = 0;
static bool inPause = false;
static bool playing = false;

static void stop() {
    if (timer != nullptr) {
        esp_timer_stop(timer);
    }
    if (playing) {
        ledcWriteTone(PWM_CHANNEL, 0);
        ledcDetachPin(BUZZER_PIN);
        digitalWrite(BUZZER_PIN, LOW);
    }
    playing = false;
}

static void step(void*) {
    std::lock_guard<std::mutex> lock(mutex);
    if (!playing) {
        return;
    }
    float milliseconds;
    if (inPause) {
        ledcWriteTone(PWM_CHANNEL, 0);
        milliseconds = PAUSE_SHARE * current[nextNote - 1].milliseconds;
    } else if (nextNote < current.size()) {
        ledcWriteTone(PWM_CHANNEL, current[nextNote].frequency);
        milliseconds = current[nextNote].milliseconds;
        nextNote++;
    } else {
        stop();
        return;
    }
    inPause = !inPause;
    esp_timer_start_once(timer, static_cast<uint64_t>(milliseconds) * 1000);
}

void Speaker::setup() {
    pinMode(BUZZER_PIN, OUTPUT);
    digitalWrite(BUZZER_PIN, LOW);
    esp_timer_create_args_t arguments = {};
    arguments.callback = step;
    arguments.name = "melody";
    esp_timer_create(&arguments, &timer);
}

void Speaker::play(const Melody& melody) {
    std::lock_guard<std::mutex> lock(mutex);
    if (timer == nullptr) {
        return;
    }
    stop();
    current = melody;
    nextNote = 0;
    inPause = false;
    playing = true;
    ledcSetup(PWM_CHANNEL, PWM_START_FREQUENCY, PWM_BITS);
    ledcAttachPin(BUZZER_PIN, PWM_CHANNEL);
    ledcWriteTone(PWM_CHANNEL, 0);
    esp_timer_start_once(timer, 0);
}

bool Speaker::isPlaying() {
    std::lock_guard<std::mutex> lock(mutex);
    return playing;
}
