#include "fall_detection.h"
#include "simulation_config.h"

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <math.h>

static FallState currentState = FALL_STATE_NORMAL;
static uint32_t stateEnterMs = 0;
static uint32_t freefallStartMs = 0;
static uint32_t impactDetectedMs = 0;

const char* getFallStateName(FallState state) {
    switch (state) {
        case FALL_STATE_NORMAL:               return "NORMAL";
        case FALL_STATE_WALKING:              return "WALKING";
        case FALL_STATE_SUDDEN_MOVEMENT:      return "SUDDEN_MOVEMENT";
        case FALL_STATE_FREEFALL:             return "FREEFALL";
        case FALL_STATE_IMPACT:               return "IMPACT";
        case FALL_STATE_POST_FALL_IMMOBILITY: return "POST_FALL_IMMOBILITY";
        case FALL_STATE_FALL_CONFIRMED:       return "FALL_CONFIRMED";
        default:                              return "UNKNOWN";
    }
}

static void transitionTo(FallState newState, uint32_t nowMs) {
    if (currentState == newState) return;

    currentState = newState;
    stateEnterMs = nowMs;

    const char* stateStr = getFallStateName(newState);
    updateFallStatus(stateStr);

    SystemState snap;
    getSystemStateSnapshot(snap);
    Serial.printf("[FALL-SM] Transisi -> %s (Safety: %s) @ %lu ms\n",
                  stateStr, snap.safety_status, (unsigned long)nowMs);
}

void initFallDetection() {
    currentState = FALL_STATE_NORMAL;
    stateEnterMs = millis();
    freefallStartMs = 0;
    impactDetectedMs = 0;
    updateFallStatus("NORMAL");
}

void resetFallDetection() {
    initFallDetection();
    Serial.println("[FALL-SM] Status Fall Detection di-reset ke NORMAL.");
}

FallState getCurrentFallState() {
    return currentState;
}

static void processFallSample(const SensorSample& s) {
    uint32_t now = s.timestamp_ms;
    float acc = s.acc_mag;
    float gyro = s.gyro_mag;

    switch (currentState) {
        case FALL_STATE_NORMAL:
            if (acc < FALL_FREEFALL_THRESHOLD) {
                freefallStartMs = now;
                transitionTo(FALL_STATE_FREEFALL, now);
            } else if (acc > FALL_SUDDEN_THRESHOLD || gyro > 3.5f) {
                transitionTo(FALL_STATE_SUDDEN_MOVEMENT, now);
            } else if (acc > FALL_WALKING_THRESHOLD) {
                transitionTo(FALL_STATE_WALKING, now);
            }
            break;

        case FALL_STATE_WALKING:
            if (acc < FALL_FREEFALL_THRESHOLD) {
                freefallStartMs = now;
                transitionTo(FALL_STATE_FREEFALL, now);
            } else if (acc > FALL_SUDDEN_THRESHOLD || gyro > 3.5f) {
                transitionTo(FALL_STATE_SUDDEN_MOVEMENT, now);
            } else if (acc <= FALL_WALKING_THRESHOLD && (now - stateEnterMs > 1200)) {
                transitionTo(FALL_STATE_NORMAL, now);
            }
            break;

        case FALL_STATE_SUDDEN_MOVEMENT:
            if (acc < FALL_FREEFALL_THRESHOLD) {
                freefallStartMs = now;
                transitionTo(FALL_STATE_FREEFALL, now);
            } else if ((now - stateEnterMs > 1500) && (acc < FALL_WALKING_THRESHOLD)) {
                transitionTo(FALL_STATE_NORMAL, now);
            }
            break;

        case FALL_STATE_FREEFALL:
            if (acc > FALL_IMPACT_THRESHOLD && (now - freefallStartMs >= FALL_FREEFALL_MIN_MS)) {
                impactDetectedMs = now;
                transitionTo(FALL_STATE_IMPACT, now);
            } else if (now - freefallStartMs > FALL_IMPACT_WINDOW_MS) {
                transitionTo(FALL_STATE_NORMAL, now);
            }
            break;

        case FALL_STATE_IMPACT:
            if (acc < FALL_IMPACT_THRESHOLD) {
                transitionTo(FALL_STATE_POST_FALL_IMMOBILITY, now);
            }
            break;

        case FALL_STATE_POST_FALL_IMMOBILITY: {
            bool isMotionless = (fabsf(acc - 9.81f) <= FALL_IMMOBILITY_TOLERANCE) &&
                                (gyro <= FALL_IMMOBILITY_GYRO_MAX);

            if (!isMotionless) {
                Serial.println("[FALL-SM] Gerakan aktif terdeteksi pasca-impact -> False alarm dibatalkan.");
                transitionTo(FALL_STATE_NORMAL, now);
            } else if (now - stateEnterMs >= FALL_IMMOBILITY_TIME_MS) {
                transitionTo(FALL_STATE_FALL_CONFIRMED, now);
            }
            break;
        }

        case FALL_STATE_FALL_CONFIRMED:
            break;
    }
}

static void fallDetectionTaskLoop(void* pvParameters) {
    SensorSample sample;
    for (;;) {
        if (xQueueReceive(fallQueue, &sample, pdMS_TO_TICKS(100)) == pdTRUE) {
            processFallSample(sample);
        }
    }
}

void startFallDetectionTask() {
    xTaskCreatePinnedToCore(
        fallDetectionTaskLoop,
        "TaskFallDetect",
        4096,
        NULL,
        3,
        NULL,
        1
    );
}