#ifndef FATIGUE_FEATURES_H
#define FATIGUE_FEATURES_H

#include <Arduino.h>

enum FatigueDataMode {
    FATIGUE_MODE_SIMULATED = 0,
    FATIGUE_MODE_DATASET,
    FATIGUE_MODE_REAL_SENSOR
};

struct FatigueFeatureVector {
    // Fitur Heart Rate
    float hr_mean;
    float hr_min;
    float hr_max;
    float hr_std;
    float hr_delta;           // Perubahan HR dari awal window ke sampel terbaru

    // Fitur Accelerometer Magnitude
    float acc_mean;
    float acc_std;
    float acc_rms;

    // Fitur Gyroscope Magnitude
    float gyro_mean;
    float gyro_std;
    float gyro_rms;

    // Fitur Gabungan Aktivitas Gerak
    float movement_intensity; // Indeks dinamis gerakan (deviasi dari 1G + gyro)
    uint16_t sample_count;
};

void initFatigueFeatures();
void setFatigueDataMode(FatigueDataMode mode);
FatigueDataMode getFatigueDataMode();
const char* getFatigueDataModeName();

void pushFatigueWindowSample(float hr, float accMag, float gyroMag);
bool computeFatigueFeatures(FatigueFeatureVector& outFeatures);

#endif // FATIGUE_FEATURES_H