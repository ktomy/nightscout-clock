#include "faces/BGDisplayFaceGraphBase.h"
#include "globals.h"
#include "managers/BGDisplayManager.h"

void BGDisplayFaceGraph::showReadings(const GlucoseReadings& readings, bool dataIsOld) const {
    showGraph(0, MATRIX_WIDTH, 180, readings);
}
