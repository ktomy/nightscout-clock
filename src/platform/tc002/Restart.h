#ifndef TC002_RESTART_H
#define TC002_RESTART_H

namespace Restart {
// Runs `callback` before the restarts that the firmware makes itself.
void before(void (*callback)());
}  // namespace Restart

#endif
