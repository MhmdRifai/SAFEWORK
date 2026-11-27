#ifndef DATA_MANAGER_H
#define DATA_MANAGER_H

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/queue.h>

struct SensorSample {
    float acc_x;
    float acc_y;
    float acc_z;
    float acc_mag;
    float gyro_x;
    float gyro_y;
    float gyro_z;
    float gyro_mag;
    uint32_t timestamp_ms;
};

struct AlertEvent {
    char event_type[24];
    char reason[20];
    char emergency_status[16];
    char zone[16];
    float heart_rate;
    float acc_mag;
    uint32_t timestamp_ms;
};

struct SystemState {
    char device_id[24];
    char worker_id[24];
    char data_source[16];

    float acc_x;
    float acc_y;
    float acc_z;
    float acc_mag;
    float gyro_x;
    float gyro_y;
    float gyro_z;
    float gyro_mag;

    float heart_rate;
    int32_t ppg_ir;
    int32_t ppg_red;

    float hr_mean;
    float hr_delta;
    float acc_rms;
    float gyro_rms;
    float movement_intensity;
    char fatigue_mode[16];
    char model_type[16];
    uint32_t ml_infer_us;

    char zone[16];
    char zone_name[20];
    int rssi;
    bool beacon_visible;

    char fall_status[24];
    char fatigue_status[16];
    float fatigue_score;

    char emergency_status[20];
    char emergency_reason[20];
    uint32_t emergency_timestamp_ms;
    bool alarm_silenced;

    char safety_status[16];
    bool mqtt_connected;
};

extern SemaphoreHandle_t stateMutex;
extern SemaphoreHandle_t i2cMutex;
extern QueueHandle_t fallQueue;
extern QueueHandle_t alertQueue;

bool initDataManager();
void updateMotionState(const SensorSample& sample);
void updateCardiacState(float hr, int32_t ir, int32_t red);
void updateFallStatus(const char* fallStatus);
void updateFatigueState(float score, const char* status, float hrMean, float hrDelta,
                        float accRms, float gyroRms, float moveIntensity, const char* modeLabel);
void updateFatigueMlMetrics(uint32_t inferUs, const char* modelType);
void updateBleZoneState(const char* zoneId, const char* zoneName, int rssi, bool visible);
void updateEmergencyState(const char* status, const char* reason, uint32_t eventTsMs, bool silenced);
void updateMqttConnectionState(bool connected);
bool enqueueAlertEvent(const AlertEvent& ev);
void getSystemStateSnapshot(SystemState& outState);

#endif // DATA_MANAGER_H