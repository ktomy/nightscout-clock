#include "platform/LedPanel.h"

#include <fcntl.h>
#include <linux/spi/spidev.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <thread>

#include "globals.h"
#include "platform/tc002/Files.h"

// The panel takes whole frames over SPI: 16 rows of 52 LEDs with red, green and blue, each row filled up
// with 36 zero bytes. A pin frames the transfer. It has no brightness of its own.
static const int ROW_BYTES = MATRIX_WIDTH * 3 + 36;
static const int FRAME_BYTES = ROW_BYTES * MATRIX_HEIGHT;
static const char* PIN = "/sys/class/gpio/gpio35/direction";
// The panel misses frames that come faster.
static const auto FRAME_INTERVAL = std::chrono::milliseconds(16);
// What a frame takes on the TC001. The main loop scrolls texts by a step for every frame it shows, so
// this is what makes them as fast here.
static const auto LOOP_INTERVAL = std::chrono::milliseconds(8);
// The panel can show a single new frame only when the next one comes, so each is sent this often.
static const int SENDS = 3;

static std::mutex mutex;
static std::condition_variable changed;
static uint8_t latest[FRAME_BYTES] = {};
static int sendsLeft = 0;

#ifdef DEBUG
// For scripts/tc002/screen.py, which shows what is on the display.
static const char* PICTURE_FILE = "/tmp/nsclock.frame";

static void savePicture(uint8_t frame[FRAME_BYTES]) {
    static const int file = open(PICTURE_FILE, O_WRONLY | O_CREAT | O_CLOEXEC, 0600);
    if (pwrite(file, frame, FRAME_BYTES, 0) < 0) {
        DEBUG_PRINTLN("The picture of the display cannot be saved");
    }
}
#endif

// The pin is low while a frame is sent.
void setPin(int pin, const char* level) {
    if (pwrite(pin, level, strlen(level), 0) < 0) {
        DEBUG_PRINTLN("The display's pin cannot be set");
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

static void sendFrames() {
    int spi = open("/dev/spidev0.0", O_RDWR | O_CLOEXEC);
    int pin = open(PIN, O_WRONLY | O_CLOEXEC);
    uint8_t mode = SPI_MODE_0;
    uint8_t bits = 8;
    uint32_t speed = 10000000;
    if (spi < 0 || pin < 0 || ioctl(spi, SPI_IOC_WR_MODE, &mode) < 0 ||
        ioctl(spi, SPI_IOC_WR_BITS_PER_WORD, &bits) < 0 ||
        ioctl(spi, SPI_IOC_WR_MAX_SPEED_HZ, &speed) < 0) {
        DEBUG_PRINTLN("The display cannot be opened");
        return;
    }
    uint8_t frame[FRAME_BYTES];
    while (true) {
        {
            std::unique_lock<std::mutex> lock(mutex);
            while (sendsLeft == 0) {
                changed.wait(lock);
            }
            sendsLeft--;
            memcpy(frame, latest, sizeof(frame));
        }
        auto next = std::chrono::steady_clock::now() + FRAME_INTERVAL;
        setPin(pin, "low");
        if (write(spi, frame, sizeof(frame)) != sizeof(frame)) {
            DEBUG_PRINTLN("A frame was not sent to the display");
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        setPin(pin, "high");
#ifdef DEBUG
        savePicture(frame);
#endif
        std::this_thread::sleep_until(next);
    }
}

void LedPanel::setup() {
    if (!Files::exists(PIN)) {
        Files::tell("/sys/class/gpio/export", "35");
    }
    std::thread(sendFrames).detach();
}

static uint8_t dim(uint8_t value, uint8_t brightness) {
    int dimmed = (value * brightness + 127) / 255;
    // The strong part of a color stays on at the lowest brightness.
    if (dimmed == 0 && value >= 128 && brightness > 0) {
        return 1;
    }
    return static_cast<uint8_t>(dimmed);
}

void LedPanel::show(const Rgb frame[MATRIX_WIDTH * MATRIX_HEIGHT], uint8_t brightness) {
    static auto lastShown = std::chrono::steady_clock::time_point();
    std::this_thread::sleep_until(lastShown + LOOP_INTERVAL);
    lastShown = std::chrono::steady_clock::now();

    uint8_t bytes[FRAME_BYTES] = {};
    for (int y = 0; y < MATRIX_HEIGHT; y++) {
        for (int x = 0; x < MATRIX_WIDTH; x++) {
            Rgb pixel = frame[y * MATRIX_WIDTH + x];
            int at = y * ROW_BYTES + x * 3;
            bytes[at] = dim(pixel.r, brightness);
            bytes[at + 1] = dim(pixel.g, brightness);
            bytes[at + 2] = dim(pixel.b, brightness);
        }
    }
    std::lock_guard<std::mutex> lock(mutex);
    if (memcmp(bytes, latest, sizeof(latest)) != 0) {
        memcpy(latest, bytes, sizeof(latest));
        sendsLeft = SENDS;
        changed.notify_one();
    }
}
