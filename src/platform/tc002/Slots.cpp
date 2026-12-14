#include "platform/tc002/Slots.h"

#include <cstdlib>

#include "platform/tc002/Files.h"

static const std::string STATE_FILE = std::string(Slots::DIRECTORY) + "/state";

static bool isSlot(char slot) { return slot == Slots::INSTALLED || slot == 'a' || slot == 'b'; }

Slots::State Slots::read() {
    State state;
    std::string text;
    if (Files::read(STATE_FILE, text) && text.size() >= 4 && isSlot(text[0]) && isSlot(text[1])) {
        state.selected = text[0];
        state.previous = text[1];
        state.failed = text[2];
        state.trial = static_cast<Trial>(text[3]);
    }
    return state;
}

bool Slots::write(const State& state) {
    const char text[] = {
        state.selected, state.previous, state.failed, static_cast<char>(state.trial), '\n'};
    return Files::write(STATE_FILE, std::string(text, sizeof(text)));
}

std::string Slots::path(char slot) {
    if (slot == INSTALLED) {
        const char* installed = getenv(INSTALLED_PATH_VARIABLE);
        return installed != nullptr ? installed : "/res/bin/nsclock";
    }
    return std::string(DIRECTORY) + "/" + slot;
}

char Slots::choose() {
    State state = read();
    if (state.trial == Trial::RUNNING) {
        state.failed = state.selected;
        state.selected = state.previous;
        state.trial = Trial::OVER;
        write(state);
    } else if (state.trial == Trial::WAITING) {
        // A trial that cannot be recorded would never end.
        state.trial = Trial::RUNNING;
        if (!write(state)) {
            return state.previous;
        }
    }
    return Files::exists(path(state.selected)) ? state.selected : INSTALLED;
}
