#include "data_manager.h"
#include "config.h"
#include "simulation_config.h"
#include <string.h>

SemaphoreHandle_t stateMutex = NULL;
SemaphoreHandle_t i2cMutex = NULL;
QueueHandle_t fallQueue = NULL;
QueueHandle_t alertQueue = NULL;

static SystemState sharedState;

static void recalculateSafetyStatusLocked() {
    if (strcmp(sharedState.emergency_status, "ACTIVE") == 0 ||
        strcmp(sharedState.emergency_status, "SILENCED") == 0 ||
        strcmp(sharedState.fall_status, "FALL_CONFIRMED") == 0) {
        strncpy(sharedState.safety_status, "DANGER", sizeof(sharedState.safety_status) - 1);
    } else if (strcmp(sharedState.fall_status, "FREEFALL") == 0 ||
               strcmp(sharedState.fall_status, "IMPACT") == 0 ||
               strcmp(sharedState.fall_status, "POST_FALL_IMMOBILITY") == 0 ||
               strcmp(sharedState.fall_status, "SUDDEN_MOVEMENT") == 0 ||
               strcmp(sharedState.fatigue_status, "HIGH") == 0 ||
               !sharedState.beacon_visible) {
        strncpy(sharedState.safety_status, "WARNING", sizeof(sharedState.safety_status) - 1);
    } else {
        strncpy(sharedState.safety_status, "SAFE", sizeof(sharedState.safety_status) - 1);
    }
    sharedState.safety_status[sizeof(sharedState.safety_status) - 1] = '\0';
}

bool initDataManager() {
    stateMutex = xSemaphoreCreateMutex();
    i2cMutex = xSemaphoreCreateMutex();
    fallQueue = xQueueCreate(25, sizeof(SensorSample));
    alertQueue = xQueueCreate(10, sizeof(AlertEvent));

    if (stateMutex == NULL || i2cMutex == NULL || fallQueue == NULL || alertQueue == NULL) {
        return false;
    }

    memset(&sharedState, 0, sizeof(SystemState));
    strncpy(sharedState.device_id, DEVICE_ID, sizeof(sharedState.device_id) - 1);
    strncpy(sharedState.worker_id, WORKER_ID, sizeof(sharedState.worker_id) - 1);
    strncpy(sharedState.data_source, DATA_SOURCE_LABEL, sizeof(sharedState.data_source) - 1);

    sharedState.acc_z = 9.81f;
    sharedState.acc_mag = 9.81f;
    sharedState.acc_rms = 9.81f;
    sharedState.heart_rate = SIM_BASELINE_HR;
    sharedState.hr_mean = SIM_BASELINE_HR;
    strncpy(sharedState.fatigue_mode, "SIMULATED", sizeof(sharedState.fatigue_mode) - 1);
    strncpy(sharedState.model_type, "EDGE_RF", sizeof(sharedState.model_type) - 1);
    sharedState.ml_infer_us = 0;

    strncpy(sharedState.zone, SIM_DEFAULT_ZONE, sizeof(sharedState.zone) - 1);
    strncpy(sharedState.zone_name, SIM_DEFAULT_ZONE_NAME, sizeof(sharedState.zone_name) - 1);
    sharedState.rssi = SIM_DEFAULT_RSSI;
    sharedState.beacon_visible = true;

    strncpy(sharedState.fall_status, "NORMAL", sizeof(sharedState.fall_status) - 1);
    strncpy(sharedState.fatigue_status, "LOW", sizeof(sharedState.fatigue_status) - 1);
    sharedState.fatigue_score = 0.15f;

    strncpy(sharedState.emergency_status, "INACTIVE", sizeof(sharedState.emergency_status) - 1);
    strncpy(sharedState.emergency_reason, "NONE", sizeof(sharedState.emergency_reason) - 1);
    sharedState.emergency_timestamp_ms = 0;
    sharedState.alarm_silenced = false;

    strncpy(sharedState.safety_status, "SAFE", sizeof(sharedState.safety_status) - 1);
    sharedState.mqtt_connected = false;

    return true;
}

void updateMotionState(const SensorSample& sample) {
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        sharedState.acc_x = sample.acc_x;
        sharedState.acc_y = sample.acc_y;
        sharedState.acc_z = sample.acc_z;
        sharedState.acc_mag = sample.acc_mag;
        sharedState.gyro_x = sample.gyro_x;
        sharedState.gyro_y = sample.gyro_y;
        sharedState.gyro_z = sample.gyro_z;
        sharedState.gyro_mag = sample.gyro_mag;
        xSemaphoreGive(stateMutex);
    }
}

void updateCardiacState(float hr, int32_t ir, int32_t red) {
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        sharedState.heart_rate = hr;
        sharedState.ppg_ir = ir;
        sharedState.ppg_red = red;
        xSemaphoreGive(stateMutex);
    }
}

void updateFallStatus(const char* fallStatus) {
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        strncpy(sharedState.fall_status, fallStatus, sizeof(sharedState.fall_status) - 1);
        sharedState.fall_status[sizeof(sharedState.fall_status) - 1] = '\0';
        recalculateSafetyStatusLocked();
        xSemaphoreGive(stateMutex);
    }
}

void updateFatigueState(float score, const char* status, float hrMean, float hrDelta,
                        float accRms, float gyroRms, float moveIntensity, const char* modeLabel) {
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        sharedState.fatigue_score = score;
        strncpy(sharedState.fatigue_status, status, sizeof(sharedState.fatigue_status) - 1);
        sharedState.fatigue_status[sizeof(sharedState.fatigue_status) - 1] = '\0';

        sharedState.hr_mean = hrMean;
        sharedState.hr_delta = hrDelta;
        sharedState.acc_rms = accRms;
        sharedState.gyro_rms = gyroRms;
        sharedState.movement_intensity = moveIntensity;

        strncpy(sharedState.fatigue_mode, modeLabel, sizeof(sharedState.fatigue_mode) - 1);
        sharedState.fatigue_mode[sizeof(sharedState.fatigue_mode) - 1] = '\0';

        recalculateSafetyStatusLocked();
        xSemaphoreGive(stateMutex);
    }
}

void updateFatigueMlMetrics(uint32_t inferUs, const char* modelType) {
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        sharedState.ml_infer_us = inferUs;
        strncpy(sharedState.model_type, modelType, sizeof(sharedState.model_type) - 1);
        sharedState.model_type[sizeof(sharedState.model_type) - 1] = '\0';
        xSemaphoreGive(stateMutex);
    }
}

void updateBleZoneState(const char* zoneId, const char* zoneName, int rssi, bool visible) {
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        strncpy(sharedState.zone, zoneId, sizeof(sharedState.zone) - 1);
        sharedState.zone[sizeof(sharedState.zone) - 1] = '\0';

        strncpy(sharedState.zone_name, zoneName, sizeof(sharedState.zone_name) - 1);
        sharedState.zone_name[sizeof(sharedState.zone_name) - 1] = '\0';

        sharedState.rssi = rssi;
        sharedState.beacon_visible = visible;
        recalculateSafetyStatusLocked();
        xSemaphoreGive(stateMutex);
    }
}

void updateEmergencyState(const char* status, const char* reason, uint32_t eventTsMs, bool silenced) {
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        strncpy(sharedState.emergency_status, status, sizeof(sharedState.emergency_status) - 1);
        sharedState.emergency_status[sizeof(sharedState.emergency_status) - 1] = '\0';

        strncpy(sharedState.emergency_reason, reason, sizeof(sharedState.emergency_reason) - 1);
        sharedState.emergency_reason[sizeof(sharedState.emergency_reason) - 1] = '\0';

        sharedState.emergency_timestamp_ms = eventTsMs;
        sharedState.alarm_silenced = silenced;

        recalculateSafetyStatusLocked();
        xSemaphoreGive(stateMutex);
    }
}

void updateMqttConnectionState(bool connected) {
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        sharedState.mqtt_connected = connected;
        xSemaphoreGive(stateMutex);
    }
}

bool enqueueAlertEvent(const AlertEvent& ev) {
    if (alertQueue == NULL) return false;
    if (uxQueueSpacesAvailable(alertQueue) == 0) {
        AlertEvent discarded;
        xQueueReceive(alertQueue, &discarded, 0);
    }
    return xQueueSend(alertQueue, &ev, 0) == pdTRUE;
}

void getSystemStateSnapshot(SystemState& outState) {
    if (xSemaphoreTake(stateMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        memcpy(&outState, &sharedState, sizeof(SystemState));
        xSemaphoreGive(stateMutex);
    }
}