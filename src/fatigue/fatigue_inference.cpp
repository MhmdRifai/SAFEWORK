#include "fatigue_inference.h"
#include "fatigue_ml_model.h"
#include "../utils/data_manager.h"
#include "simulation_config.h"

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

static float clampFloat(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

void initFatigueMonitoring() {
    initFatigueFeatures();
    updateFatigueState(0.15f, "LOW", SIM_BASELINE_HR, 0.0f, 9.81f, 0.0f, 0.0f,
                       getFatigueDataModeName());
    updateFatigueMlMetrics(0, FATIGUE_USE_EDGE_ML ? "EDGE_RF" : "HEURISTIC");
}

float evaluateBaselineFatigueScore(const FatigueFeatureVector& f, const char** outLabel) {
    float hrLoad = clampFloat((f.hr_mean - 70.0f) / 75.0f, 0.0f, 1.0f);
    float hrTrendFactor = clampFloat(f.hr_delta / 12.0f, 0.0f, 1.0f);
    float activityCompensation = clampFloat(f.movement_intensity / 3.5f, 0.0f, 1.0f);
    float mismatchLoad = hrLoad * (1.0f - 0.65f * activityCompensation);

    float score = (0.45f * mismatchLoad) + (0.30f * hrLoad) + (0.25f * hrTrendFactor);
    score = clampFloat(score, 0.05f, 0.99f);

    if (score >= FATIGUE_SCORE_HIGH) {
        *outLabel = "HIGH";
    } else if (score >= FATIGUE_SCORE_MODERATE) {
        *outLabel = "MODERATE";
    } else {
        *outLabel = "LOW";
    }

    return score;
}

static void runFatigueEvaluation(const FatigueFeatureVector& feat) {
    const char* label = "LOW";
    float score = 0.0f;
    uint32_t inferUs = 0;
    const char* modelType = "HEURISTIC";

    if (FATIGUE_USE_EDGE_ML) {
        EdgeMlPrediction pred;
        predictFatigueEdgeML(feat, pred);
        score = pred.fatigue_score;
        label = pred.label;
        inferUs = pred.inference_time_us;
        modelType = "EDGE_RF";
    } else {
        uint32_t t0 = micros();
        score = evaluateBaselineFatigueScore(feat, &label);
        inferUs = micros() - t0;
    }

    updateFatigueState(score, label, feat.hr_mean, feat.hr_delta,
                       feat.acc_rms, feat.gyro_rms, feat.movement_intensity,
                       getFatigueDataModeName());
    updateFatigueMlMetrics(inferUs, modelType);
}

void injectDatasetSample(float hr, float accMag, float gyroMag) {
    setFatigueDataMode(FATIGUE_MODE_DATASET);
    pushFatigueWindowSample(hr, accMag, gyroMag);

    FatigueFeatureVector feat;
    if (computeFatigueFeatures(feat)) {
        runFatigueEvaluation(feat);
        SystemState snap;
        getSystemStateSnapshot(snap);
        Serial.printf("[FATIGUE-DATASET] Model=%s (%lu us) | HR_Mean=%.1f | MoveIdx=%.2f -> Score=%.2f (%s)\n",
                      snap.model_type, (unsigned long)snap.ml_infer_us,
                      feat.hr_mean, feat.movement_intensity, snap.fatigue_score, snap.fatigue_status);
    }
}

static void fatigueTaskLoop(void* pvParameters) {
    const TickType_t xFrequency = pdMS_TO_TICKS(1000);
    TickType_t xLastWakeTime = xTaskGetTickCount();

    uint8_t printDivider = 0;

    for (;;) {
        if (getFatigueDataMode() != FATIGUE_MODE_DATASET) {
            SystemState snap;
            getSystemStateSnapshot(snap);

            pushFatigueWindowSample(snap.heart_rate, snap.acc_mag, snap.gyro_mag);

            FatigueFeatureVector feat;
            if (computeFatigueFeatures(feat)) {
                runFatigueEvaluation(feat);

                printDivider++;
                if (printDivider >= 3) {
                    printDivider = 0;
                    SystemState updated;
                    getSystemStateSnapshot(updated);
                    Serial.printf("[FATIGUE-ML] Model=%s (%lu us) | HR=%.1f (dHR=%+.1f) | MoveIdx=%.2f -> Score=%.2f [%s]\n",
                                  updated.model_type, (unsigned long)updated.ml_infer_us,
                                  feat.hr_mean, feat.hr_delta, feat.movement_intensity,
                                  updated.fatigue_score, updated.fatigue_status);
                }
            }
        }

        vTaskDelayUntil(&xLastWakeTime, xFrequency);
    }
}

void startFatigueTask() {
    xTaskCreatePinnedToCore(
        fatigueTaskLoop,
        "TaskFatigue",
        4096,
        NULL,
        2,
        NULL,
        1
    );
}