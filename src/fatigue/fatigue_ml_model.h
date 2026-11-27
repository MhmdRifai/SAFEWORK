#ifndef FATIGUE_ML_MODEL_H
#define FATIGUE_ML_MODEL_H

#include "fatigue_features.h"

struct EdgeMlPrediction {
    float prob_low;
    float prob_moderate;
    float prob_high;
    float fatigue_score;
    const char* label;
    uint32_t inference_time_us;
};

void predictFatigueEdgeML(const FatigueFeatureVector& features, EdgeMlPrediction& outPred);

#endif // FATIGUE_ML_MODEL_H