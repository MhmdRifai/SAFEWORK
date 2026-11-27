#include "fatigue_features.h"
#include "simulation_config.h"
#include <math.h>

static float hrBuffer[FATIGUE_WINDOW_SIZE];
static float accBuffer[FATIGUE_WINDOW_SIZE];
static float gyroBuffer[FATIGUE_WINDOW_SIZE];

static uint16_t headIdx = 0;
static uint16_t count = 0;
static FatigueDataMode currentDataMode = FATIGUE_MODE_SIMULATED;

void initFatigueFeatures() {
    headIdx = 0;
    count = 0;
    currentDataMode = FATIGUE_MODE_SIMULATED;
    for (int i = 0; i < FATIGUE_WINDOW_SIZE; i++) {
        hrBuffer[i] = SIM_BASELINE_HR;
        accBuffer[i] = 9.81f;
        gyroBuffer[i] = 0.0f;
    }
}

void setFatigueDataMode(FatigueDataMode mode) {
    currentDataMode = mode;
}

FatigueDataMode getFatigueDataMode() {
    return currentDataMode;
}

const char* getFatigueDataModeName() {
    switch (currentDataMode) {
        case FATIGUE_MODE_DATASET:     return "DATASET";
        case FATIGUE_MODE_REAL_SENSOR: return "REAL_SENSOR";
        case FATIGUE_MODE_SIMULATED:
        default:                       return "SIMULATED";
    }
}

void pushFatigueWindowSample(float hr, float accMag, float gyroMag) {
    hrBuffer[headIdx] = hr;
    accBuffer[headIdx] = accMag;
    gyroBuffer[headIdx] = gyroMag;

    headIdx = (headIdx + 1) % FATIGUE_WINDOW_SIZE;
    if (count < FATIGUE_WINDOW_SIZE) {
        count++;
    }
}

bool computeFatigueFeatures(FatigueFeatureVector& out) {
    if (count == 0) return false;

    out.sample_count = count;

    // Indeks sampel tertua dan terbaru dalam circular buffer
    uint16_t oldestIdx = (count < FATIGUE_WINDOW_SIZE) ? 0 : headIdx;
    uint16_t newestIdx = (headIdx + FATIGUE_WINDOW_SIZE - 1) % FATIGUE_WINDOW_SIZE;

    float sumHr = 0.0f, minHr = 999.0f, maxHr = 0.0f;
    float sumAcc = 0.0f, sumAccSq = 0.0f;
    float sumGyro = 0.0f, sumGyroSq = 0.0f;
    float sumDynAcc = 0.0f;

    for (uint16_t i = 0; i < count; i++) {
        uint16_t idx = (oldestIdx + i) % FATIGUE_WINDOW_SIZE;
        float h = hrBuffer[idx];
        float a = accBuffer[idx];
        float g = gyroBuffer[idx];

        sumHr += h;
        if (h < minHr) minHr = h;
        if (h > maxHr) maxHr = h;

        sumAcc += a;
        sumAccSq += (a * a);
        sumDynAcc += fabsf(a - 9.81f);

        sumGyro += g;
        sumGyroSq += (g * g);
    }

    out.hr_mean = sumHr / count;
    out.hr_min = minHr;
    out.hr_max = maxHr;
    out.hr_delta = hrBuffer[newestIdx] - hrBuffer[oldestIdx];

    out.acc_mean = sumAcc / count;
    out.acc_rms = sqrtf(sumAccSq / count);

    out.gyro_mean = sumGyro / count;
    out.gyro_rms = sqrtf(sumGyroSq / count);

    // Hitung standar deviasi (std)
    float varHr = 0.0f, varAcc = 0.0f, varGyro = 0.0f;
    for (uint16_t i = 0; i < count; i++) {
        uint16_t idx = (oldestIdx + i) % FATIGUE_WINDOW_SIZE;
        float dh = hrBuffer[idx] - out.hr_mean;
        float da = accBuffer[idx] - out.acc_mean;
        float dg = gyroBuffer[idx] - out.gyro_mean;
        varHr += dh * dh;
        varAcc += da * da;
        varGyro += dg * dg;
    }

    out.hr_std = sqrtf(varHr / count);
    out.acc_std = sqrtf(varAcc / count);
    out.gyro_std = sqrtf(varGyro / count);

    // Indeks intensitas gerakan gabungan (komponen dinamis akselerasi + rotasi gyro)
    out.movement_intensity = (sumDynAcc / count) + (1.5f * out.gyro_mean);

    return true;
}