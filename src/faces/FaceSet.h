#ifndef FACESET_H
#define FACESET_H

#include <string>
#include <vector>

#include "faces/BGDisplayFace.h"

struct RegisteredClockFace {
    std::string id;
    std::string name;
    BGDisplayFace* instance;
};

// The faces of the clock. Each is drawn for one size of the display, so there is an implementation for
// each size, and a build contains the one for its display (MATRIX_WIDTH and MATRIX_HEIGHT). A face with
// the same ID in several sets shares its settings.
namespace FaceSet {
// Stable IDs identify faces; the order only controls navigation.
std::vector<RegisteredClockFace> create();
// The face that surprise mode shows for a moment. It cannot be selected, so create() leaves it out.
BGDisplayFace& surprise();
}  // namespace FaceSet

#endif
