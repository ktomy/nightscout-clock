#include "faces/BGDisplayFaceGraph.h"

#include "globals.h"

void BGDisplayFaceGraph::showReadings(const GlucoseReadings& readings, bool dataIsOld) const {
    showGraph(0, MATRIX_WIDTH, 180, readings);
}
