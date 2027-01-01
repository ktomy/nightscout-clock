#include "platform/Buttons.h"

#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <cstdint>
#include <cstring>

#include "utilities/Common.h"

// The buttons and the knob are two of the system's input devices. The codes are the ones their driver
// happens to use.
static int keys = -1;
static int knob = -1;
static int lastKnobValue = 0;

static int openInput(const char* wanted) {
    DIR* directory = opendir("/dev/input");
    int found = -1;
    while (const dirent* entry = directory != nullptr ? readdir(directory) : nullptr) {
        string path = string("/dev/input/") + entry->d_name;
        int device =
            entry->d_name[0] == '.' ? -1 : open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        char name[64] = {};
        if (device < 0) {
            continue;
        }
        if (found < 0 && ioctl(device, EVIOCGNAME(sizeof(name) - 1), name) >= 0 &&
            strstr(name, wanted) != nullptr) {
            found = device;
        } else {
            close(device);
        }
    }
    if (directory != nullptr) {
        closedir(directory);
    }
    return found;
}

void Buttons::setup() {
    keys = openInput("gpio_keys");
    knob = openInput("knob");
}

// `down` has a bit for each key, as the input device reports them.
static bool isKeyDown(uint8_t down[], int key) { return (down[key / 8] >> (key % 8) & 1) != 0; }

bool Buttons::isDown(Button button) {
    uint8_t down[KEY_MAX / 8 + 1] = {};
    if (keys < 0 || ioctl(keys, EVIOCGKEY(sizeof(down)), down) < 0) {
        return false;
    }
    switch (button) {
        case Button::LEFT:
            return isKeyDown(down, KEY_DOWN);
        case Button::RIGHT:
            return isKeyDown(down, KEY_RIGHT);
        case Button::SELECT:
            return isKeyDown(down, KEY_LEFT) ||
                   isKeyDown(down, KEY_UP);  // The middle button, or the knob.
    }
    return false;
}

// The knob reports the levels of its two contacts as it turns. These are the last two of one step in
// each direction.
int Buttons::takeKnobSteps() {
    int steps = 0;
    input_event event;
    while (knob >= 0 && read(knob, &event, sizeof(event)) == sizeof(event)) {
        if (event.type != EV_ABS) {
            continue;
        }
        if (lastKnobValue == 8 && event.value == 1) {
            steps++;
        } else if (lastKnobValue == 13 && event.value == 11) {
            steps--;
        }
        lastKnobValue = event.value;
    }
    return steps;
}
