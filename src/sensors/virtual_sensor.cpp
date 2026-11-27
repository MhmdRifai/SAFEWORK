#include "virtual_sensor.h"
#include "pins.h"
#include "simulation_config.h"
#include <math.h>

static VirtualActivityMode currentMode = VIRT_MODE_HARDWARE_MPU;
static uint32_t simStartMs = 0;
static uint32_t modeStartMs = 0;

void initVirtualSensor() {
    simStartMs = millis();
    modeStartMs = simStartMs;
    currentMode = VIRT_MODE_HARDWARE_MPU;
}

void setVirtualActivityMode(VirtualActivityMode mode) {
    currentMode = mode;
    modeStartMs = millis();
}

VirtualActivityMode getVirtualActivityMode() {
    return currentMode;
}

bool isVirtualMotionOverrideActive() {
    return (SIM_USE_VIRTUAL_MPU == 1) || (currentMode != VIRT_MODE_HARDWARE_MPU);
}

void readVirtualMAX30102(float& hr, int32_t& ir, int32_t& red) {
    uint32_t now = millis();
    float t = (now - simStartMs) / 1000.0f;
    float modeSec = (now - modeStartMs) / 1000.0f;

    float baseHr = SIM_BASELINE_HR;

    if (currentMode == VIRT_MODE_HARDWARE_MPU && SIM_USE_POT_HR == 1) {
        // Baca putaran potensiometer (0 - 4095) -> petakan ke 60.0 - 165.0 BPM
        int rawAdc = analogRead(PIN_SIM_HR_POT);
        baseHr = 60.0f + ((float)rawAdc / 4095.0f) * 105.0f;
        hr = baseHr + 0.8f * sinf(t * 0.5f);
    } else {
        if (currentMode == VIRT_MODE_WALKING) {
            baseHr = 96.0f;
        } else if (currentMode == VIRT_MODE_SUDDEN_MOVEMENT) {
            baseHr = 108.0f;
        } else if (currentMode == VIRT_MODE_HIGH_ACTIVITY) {
            baseHr = 118.0f;
        } else if (currentMode == VIRT_MODE_FATIGUE) {
            float drift = (modeSec < 15.0f) ? (modeSec * 1.2f) : 18.0f;
            baseHr = 124.0f + drift;
        } else if (currentMode == VIRT_MODE_FALL_SEQUENCE) {
            baseHr = 128.0f;
        }
        hr = baseHr + 2.0f * sinf(t * 0.4f);
    }

    float freqHz = hr / 60.0f;
    float pulseWave = sinf(2.0f * PI * freqHz * t);
    ir = 85000 + (int32_t)(1800.0f * pulseWave);
    red = 72000 + (int32_t)(1400.0f * pulseWave);
}

void readVirtualMPU6050(float& ax, float& ay, float& az, float& gx, float& gy, float& gz) {
    uint32_t now = millis();
    float t = (now - simStartMs) / 1000.0f;
    uint32_t elapsedMode = now - modeStartMs;

    switch (currentMode) {
        case VIRT_MODE_WALKING:
            ax = 2.2f * sinf(t * 6.0f);
            ay = 1.8f * cosf(t * 6.0f);
            az = 9.81f + 3.2f * fabsf(sinf(t * 6.0f));
            gx = 0.8f * sinf(t * 6.0f);
            gy = 0.6f * cosf(t * 6.0f);
            gz = 0.3f * sinf(t * 3.0f);
            break;

        case VIRT_MODE_HIGH_ACTIVITY:
            ax = 4.2f * sinf(t * 7.0f);
            ay = 3.8f * cosf(t * 7.0f);
            az = 9.81f + 4.5f * sinf(t * 10.0f);
            gx = 1.8f * sinf(t * 6.0f);
            gy = 1.5f * cosf(t * 6.0f);
            gz = 0.9f * sinf(t * 5.0f);
            break;

        case VIRT_MODE_FATIGUE:
            ax = 0.35f * sinf(t * 1.2f) + 0.15f * sinf(t * 9.0f);
            ay = 0.30f * cosf(t * 1.1f);
            az = 9.81f + 0.25f * sinf(t * 1.5f);
            gx = 0.12f * sinf(t * 2.0f);
            gy = 0.10f * cosf(t * 2.0f);
            gz = 0.06f;
            break;

        case VIRT_MODE_SUDDEN_MOVEMENT:
            if (elapsedMode < 300) {
                ax = 14.0f;
                ay = 12.0f;
                az = 13.5f;
                gx = 4.2f;
                gy = 3.5f;
                gz = 2.1f;
            } else {
                ax = 0.2f * sinf(t * 2.0f);
                ay = 0.2f * cosf(t * 2.0f);
                az = 9.81f;
                gx = 0.1f;
                gy = 0.1f;
                gz = 0.05f;
            }
            break;

        case VIRT_MODE_FALL_SEQUENCE:
            if (elapsedMode < 250) {
                ax = 0.8f;
                ay = 0.7f;
                az = 1.1f;
                gx = 2.8f;
                gy = 3.1f;
                gz = 1.5f;
            } else if (elapsedMode < 450) {
                ax = 18.5f;
                ay = -16.0f;
                az = 19.0f;
                gx = 5.5f;
                gy = -4.8f;
                gz = 3.2f;
            } else {
                ax = 9.75f;
                ay = 0.45f;
                az = 0.95f;
                gx = 0.01f;
                gy = 0.01f;
                gz = 0.00f;
            }
            break;

        case VIRT_MODE_NORMAL:
        default:
            ax = 0.12f * sinf(t * 1.5f);
            ay = 0.08f * cosf(t * 1.5f);
            az = 9.81f;
            gx = 0.02f * sinf(t);
            gy = 0.02f * cosf(t);
            gz = 0.01f;
            break;
    }
}