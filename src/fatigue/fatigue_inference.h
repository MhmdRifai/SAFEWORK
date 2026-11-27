#ifndef FATIGUE_INFERENCE_H
#define FATIGUE_INFERENCE_H

#include "fatigue_features.h"

void initFatigueMonitoring();
float evaluateBaselineFatigueScore(const FatigueFeatureVector& f, const char** outLabel);
void injectDatasetSample(float hr, float accMag, float gyroMag);
void startFatigueTask();

#endif // FATIGUE_INFERENCE_H