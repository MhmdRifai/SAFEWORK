#ifndef FALL_DETECTION_H
#define FALL_DETECTION_H

#include "../utils/data_manager.h"

enum FallState {
    FALL_STATE_NORMAL = 0,
    FALL_STATE_WALKING,
    FALL_STATE_SUDDEN_MOVEMENT,
    FALL_STATE_FREEFALL,
    FALL_STATE_IMPACT,
    FALL_STATE_POST_FALL_IMMOBILITY,
    FALL_STATE_FALL_CONFIRMED
};

void initFallDetection();
void resetFallDetection();
FallState getCurrentFallState();
const char* getFallStateName(FallState state);
void startFallDetectionTask();

#endif // FALL_DETECTION_H