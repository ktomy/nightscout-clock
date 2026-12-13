#ifndef PLATFORM_SPEAKER_H
#define PLATFORM_SPEAKER_H

#include "utilities/Rtttl.h"

namespace Speaker {
void setup();
// Plays the melody from its start, in place of one still playing, without waiting for its end: the main
// loop can be busy for seconds, so it must not be what moves the melody on. Safe from any task.
void play(const Melody& melody);
bool isPlaying();
}  // namespace Speaker

#endif
