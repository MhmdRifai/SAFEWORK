#include "emergency.h"
#include "fall_detection.h"
#include "../sensors/virtual_sensor.h"
#include "../utils/data_manager.h"
#include "pins.h"
#include "config.h"
#include "simulation_config.h"

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <string.h>

enum EmergencyState {
    EMRG_INACTIVE = 0,
    EMRG_ACTIVE,
    EMRG_SILENCED
};

static EmergencyState emergState = EMRG_INACTIVE;
static char currentReason[20] = "NONE";
static uint32_t eventTimestampMs = 0;

// Variabel state debouncing tombol
static bool sosStableState = HIGH;
static bool sosLastReading = HIGH;
static uint32_t sosLastDebounceMs = 0;

static bool cancelStableState = HIGH;
static bool cancelLastReading = HIGH;
static uint32_t cancelLastDebounceMs = 0;
static uint32_t cancelPressedStartMs = 0;
static bool cancelLongPressHandled = false;

// Variabel alarm non-blocking
static uint32_t lastAlarmToggleMs = 0;
static bool alarmPulseOn = false;

// Flag untuk menandai bahwa TaskMQTT mengambil alih konsumsi alertQueue
static bool mqttConsumerActive = false;

static void pushAlertToQueue(const char* eventType, const char* statusStr, const char* reasonStr, uint32_t tsMs) {
    SystemState snap;
    getSystemStateSnapshot(snap);

    AlertEvent ev;
    memset(&ev, 0, sizeof(AlertEvent));
    strncpy(ev.event_type, eventType, sizeof(ev.event_type) - 1);
    strncpy(ev.reason, reasonStr, sizeof(ev.reason) - 1);
    strncpy(ev.emergency_status, statusStr, sizeof(ev.emergency_status) - 1);
    strncpy(ev.zone, snap.zone, sizeof(ev.zone) - 1);
    ev.heart_rate = snap.heart_rate;
    ev.acc_mag = snap.acc_mag;
    ev.timestamp_ms = tsMs;

    enqueueAlertEvent(ev);

    // Jika TaskMQTT belum aktif, cetak preview JSON ke Serial Monitor
    if (!mqttConsumerActive) {
        AlertEvent preview;
        if (xQueueReceive(alertQueue, &preview, 0) == pdTRUE) {
            Serial.printf("[ALERT-QUEUE] Ready for MQTT -> {\"device_id\":\"%s\",\"data_source\":\"%s\",\"event\":\"%s\",\"reason\":\"%s\",\"emergency_status\":\"%s\",\"zone\":\"%s\",\"timestamp_ms\":%lu}\n",
                          DEVICE_ID, DATA_SOURCE_LABEL, preview.event_type, preview.reason,
                          preview.emergency_status, preview.zone, (unsigned long)preview.timestamp_ms);
        }
    }
}

static void stopLocalAlarmOutputs() {
    alarmPulseOn = false;
    digitalWrite(PIN_VIBRATION_LED, LOW);
    noTone(PIN_BUZZER);
}

void initEmergencySystem() {
    pinMode(PIN_BTN_SOS, INPUT_PULLUP);
    pinMode(PIN_BTN_CANCEL, INPUT_PULLUP);
    pinMode(PIN_VIBRATION_LED, OUTPUT);
    pinMode(PIN_BUZZER, OUTPUT);

    stopLocalAlarmOutputs();
    emergState = EMRG_INACTIVE;
    strncpy(currentReason, "NONE", sizeof(currentReason) - 1);
    eventTimestampMs = 0;
    updateEmergencyState("INACTIVE", "NONE", 0, false);
}

void setEmergencyMqttConsumerActive(bool active) {
    mqttConsumerActive = active;
}

void triggerEmergencyAlert(const char* reason) {
    // Hindari pemicu berulang untuk alasan yang sama jika darurat sudah aktif
    if (emergState != EMRG_INACTIVE && strcmp(currentReason, reason) == 0) {
        return;
    }

    uint32_t now = millis();
    emergState = EMRG_ACTIVE;
    strncpy(currentReason, reason, sizeof(currentReason) - 1);
    currentReason[sizeof(currentReason) - 1] = '\0';
    eventTimestampMs = now;
    lastAlarmToggleMs = now;
    alarmPulseOn = true;

    digitalWrite(PIN_VIBRATION_LED, HIGH);
    tone(PIN_BUZZER, 2200);

    updateEmergencyState("ACTIVE", currentReason, eventTimestampMs, false);
    Serial.printf("[EMERGENCY] DARURAT AKTIF! Alasan=%s | Timestamp=%lu ms\n",
                  currentReason, (unsigned long)eventTimestampMs);

    pushAlertToQueue("EMERGENCY_TRIGGERED", "ACTIVE", currentReason, eventTimestampMs);
}

void silenceEmergencyAlarm() {
    if (emergState != EMRG_ACTIVE) return;

    emergState = EMRG_SILENCED;
    stopLocalAlarmOutputs();

    // Status kejadian TETAP dipertahankan (SILENCED, bukan INACTIVE)
    updateEmergencyState("SILENCED", currentReason, eventTimestampMs, true);
    Serial.printf("[EMERGENCY] ALARM DIBUNGKAM (MUTE) | Status kejadian tetap aktif (Alasan=%s, Ts=%lu ms)\n",
                  currentReason, (unsigned long)eventTimestampMs);

    pushAlertToQueue("ALARM_SILENCED", "SILENCED", currentReason, millis());
}

void clearEmergencyIncident() {
    if (emergState == EMRG_INACTIVE && getCurrentFallState() == FALL_STATE_NORMAL) {
        return;
    }

    uint32_t clearTs = millis();
    emergState = EMRG_INACTIVE;
    strncpy(currentReason, "NONE", sizeof(currentReason) - 1);
    eventTimestampMs = 0;
    stopLocalAlarmOutputs();

    updateEmergencyState("INACTIVE", "NONE", 0, false);

    // Jika sebelumnya dipicu oleh Fall Detection, reset juga state fall-nya
    if (getCurrentFallState() != FALL_STATE_NORMAL) {
        resetFallDetection();
        if (getVirtualActivityMode() == VIRT_MODE_FALL_SEQUENCE) {
            setVirtualActivityMode(VIRT_MODE_HARDWARE_MPU);
        }
    }

    Serial.printf("[EMERGENCY] STATUS KEJADIAN DIHAPUS (CLEARED) @ %lu ms -> Sistem kembali SAFE.\n",
                  (unsigned long)clearTs);

    pushAlertToQueue("INCIDENT_CLEARED", "INACTIVE", "NONE", clearTs);
}

static void updateButtonsNonBlocking(uint32_t now) {
    // 1. Debounce Tombol SOS (GPIO27)
    bool rawSos = digitalRead(PIN_BTN_SOS);
    if (rawSos != sosLastReading) {
        sosLastDebounceMs = now;
        sosLastReading = rawSos;
    }
    if ((now - sosLastDebounceMs) >= BTN_DEBOUNCE_MS) {
        if (rawSos != sosStableState) {
            sosStableState = rawSos;
            if (sosStableState == LOW) {
                triggerEmergencyAlert("MANUAL_SOS");
            }
        }
    }

    // 2. Debounce & Deteksi Short-Press vs Long-Press Tombol CANCEL (GPIO14)
    bool rawCancel = digitalRead(PIN_BTN_CANCEL);
    if (rawCancel != cancelLastReading) {
        cancelLastDebounceMs = now;
        cancelLastReading = rawCancel;
    }
    if ((now - cancelLastDebounceMs) >= BTN_DEBOUNCE_MS) {
        if (rawCancel != cancelStableState) {
            cancelStableState = rawCancel;
            if (cancelStableState == LOW) {
                // Tombol CANCEL baru ditekan
                cancelPressedStartMs = now;
                cancelLongPressHandled = false;
            } else {
                // Tombol CANCEL dilepas sebelum batas tahan 2 detik -> Bungkam Alarm saja
                if (!cancelLongPressHandled && emergState == EMRG_ACTIVE) {
                    silenceEmergencyAlarm();
                }
            }
        }
    }

    // Jika tombol CANCEL terus ditahan >= 2000 ms -> Hapus Status Kejadian sepenuhnya
    if (cancelStableState == LOW && !cancelLongPressHandled) {
        if ((now - cancelPressedStartMs) >= EMERGENCY_CLEAR_HOLD_MS) {
            cancelLongPressHandled = true;
            clearEmergencyIncident();
        }
    }
}

static void updateAlarmActuatorsNonBlocking(uint32_t now) {
    if (emergState == EMRG_ACTIVE) {
        if ((now - lastAlarmToggleMs) >= ALARM_PULSE_INTERVAL_MS) {
            lastAlarmToggleMs = now;
            alarmPulseOn = !alarmPulseOn;
            if (alarmPulseOn) {
                digitalWrite(PIN_VIBRATION_LED, HIGH);
                tone(PIN_BUZZER, 2200);
            } else {
                digitalWrite(PIN_VIBRATION_LED, LOW);
                noTone(PIN_BUZZER);
            }
        }
    } else {
        // Baik saat INACTIVE maupun SILENCED, buzzer dan LED getar dimatikan
        if (alarmPulseOn) {
            stopLocalAlarmOutputs();
        }
    }
}

static void emergencyTaskLoop(void* pvParameters) {
    const TickType_t xFrequency = pdMS_TO_TICKS(20); // Polling tombol responsif 50 Hz
    TickType_t xLastWakeTime = xTaskGetTickCount();

    for (;;) {
        uint32_t now = millis();

        // 1. Baca tombol SOS & CANCEL dengan debouncing
        updateButtonsNonBlocking(now);

        // 2. Pantau pemicu otomatis dari Fall Detection
        if (getCurrentFallState() == FALL_STATE_FALL_CONFIRMED && emergState == EMRG_INACTIVE) {
            triggerEmergencyAlert("AUTO_FALL");
        }

        // 3. Jalankan pola kedip Buzzer & LED Vibration secara non-blocking
        updateAlarmActuatorsNonBlocking(now);

        vTaskDelayUntil(&xLastWakeTime, xFrequency);
    }
}

void startEmergencyTask() {
    xTaskCreatePinnedToCore(
        emergencyTaskLoop,
        "TaskEmergency",
        4096,
        NULL,
        4,      // Prioritas tertinggi (4) untuk respons keselamatan instan
        NULL,
        1       // Core 1 (APP_CPU)
    );
}