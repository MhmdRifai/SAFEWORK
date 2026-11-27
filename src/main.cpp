#include <Arduino.h>
#include "pins.h"
#include "config.h"
#include "utils/data_manager.h"
#include "sensors/mpu6050_sensor.h"
#include "sensors/max30102_sensor.h"
#include "sensors/virtual_sensor.h"
#include "display/tft_display.h"
#include "safety/fall_detection.h"
#include "safety/emergency.h"
#include "fatigue/fatigue_inference.h"
#include "ble/ble_scanner.h"
#include "ble/virtual_beacon.h"
#include "comms/mqtt_manager.h"
#include "tasks/sensor_task.h"
#include "tasks/ble_task.h"
#include "tasks/mqtt_task.h"
#include "tasks/display_task.h"

void printSystemBenchmark() {
    SystemState snap;
    getSystemStateSnapshot(snap);

    Serial.println("\n================ SAFEWORK SYSTEM BENCHMARK ================");
    Serial.printf(" Uptime             : %lu detik\n", (unsigned long)(millis() / 1000));
    Serial.printf(" Free Heap RAM      : %u bytes (Min Ever: %u bytes)\n",
                  ESP.getFreeHeap(), ESP.getMinFreeHeap());
    Serial.printf(" Edge ML Model      : %s (Inference Time: %lu us)\n",
                  snap.model_type, (unsigned long)snap.ml_infer_us);
    Serial.printf(" Fatigue Output     : %s (Score: %.2f | HR_Mean: %.1f | MoveIdx: %.2f)\n",
                  snap.fatigue_status, snap.fatigue_score, snap.hr_mean, snap.movement_intensity);
    Serial.printf(" Fall Queue Free    : %u / 25 slots\n", (unsigned int)uxQueueSpacesAvailable(fallQueue));
    Serial.printf(" Alert Queue Free   : %u / 10 slots\n", (unsigned int)uxQueueSpacesAvailable(alertQueue));
    Serial.printf(" MQTT Connection    : %s\n", snap.mqtt_connected ? "ONLINE" : "OFFLINE");
    Serial.println("===========================================================\n");
}

void printTestMenu() {
    Serial.println("\n--- MENU UJI SKENARIO SAFEWORK (Ketik karakter lalu Enter) ---");
    Serial.println(" [0] Mode Kontrol Manual Canvas (MPU6050 + Pot HR + Pot ZONE_SEL)");
    Serial.println(" [1] Skenario NORMAL | [2] WALKING | [3] SUDDEN MOVEMENT");
    Serial.println(" [4] Skenario FALL SEQUENCE (Otomatis picu Emergency Alert!)");
    Serial.println(" [5] Skenario HIGH ACTIVITY | [6] Skenario FATIGUE");
    Serial.println(" [z] BLE Auto Patrol | [u] BLE Unstable | [l] BLE Beacon Lost");
    Serial.println(" [s] SILENCE Alarm | [c] CLEAR Incident | [r] RESET Total");
    Serial.println(" [m] Info Topik MQTT | [b] Cetak System & Edge ML Benchmark");
    Serial.println("---------------------------------------------------------------\n");
}

void handleSerialCommand() {
    if (Serial.available() > 0) {
        char cmd = Serial.read();
        if (cmd == '\n' || cmd == '\r') return;

        switch (cmd) {
            case '0':
                clearEmergencyIncident();
                setFatigueDataMode(FATIGUE_MODE_SIMULATED);
                setVirtualActivityMode(VIRT_MODE_HARDWARE_MPU);
                setVirtualBleScenario(BLE_SIM_POT_CONTROL);
                Serial.println("[TEST] Mode Kontrol Manual Canvas aktif.");
                break;
            case '1':
                clearEmergencyIncident();
                setFatigueDataMode(FATIGUE_MODE_SIMULATED);
                setVirtualActivityMode(VIRT_MODE_NORMAL);
                Serial.println("[TEST] Skenario 1: NORMAL Activity.");
                break;
            case '2':
                clearEmergencyIncident();
                setFatigueDataMode(FATIGUE_MODE_SIMULATED);
                setVirtualActivityMode(VIRT_MODE_WALKING);
                Serial.println("[TEST] Skenario 2: WALKING.");
                break;
            case '3':
                clearEmergencyIncident();
                setFatigueDataMode(FATIGUE_MODE_SIMULATED);
                setVirtualActivityMode(VIRT_MODE_SUDDEN_MOVEMENT);
                Serial.println("[TEST] Skenario 3: SUDDEN MOVEMENT.");
                break;
            case '4':
                clearEmergencyIncident();
                setFatigueDataMode(FATIGUE_MODE_SIMULATED);
                setVirtualActivityMode(VIRT_MODE_FALL_SEQUENCE);
                Serial.println("[TEST] Skenario 4: FALL SEQUENCE dimulai...");
                break;
            case '5':
                clearEmergencyIncident();
                setFatigueDataMode(FATIGUE_MODE_SIMULATED);
                setVirtualActivityMode(VIRT_MODE_HIGH_ACTIVITY);
                Serial.println("[TEST] Skenario 5: HIGH ACTIVITY.");
                break;
            case '6':
                clearEmergencyIncident();
                setFatigueDataMode(FATIGUE_MODE_SIMULATED);
                setVirtualActivityMode(VIRT_MODE_FATIGUE);
                Serial.println("[TEST] Skenario 6: FATIGUE SIMULATION...");
                break;
            case 'z':
            case 'Z':
                setVirtualBleScenario(BLE_SIM_AUTO_PATROL);
                Serial.println("[TEST] BLE Auto Patrol aktif.");
                break;
            case 'u':
            case 'U':
                setVirtualBleScenario(BLE_SIM_UNSTABLE_BOUNDARY);
                Serial.println("[TEST] BLE Unstable Boundary aktif.");
                break;
            case 'l':
            case 'L':
                setVirtualBleScenario(BLE_SIM_BEACON_LOST);
                Serial.println("[TEST] BLE Beacon Lost aktif.");
                break;
            case 's':
            case 'S':
                silenceEmergencyAlarm();
                break;
            case 'c':
            case 'C':
                clearEmergencyIncident();
                break;
            case 'm':
            case 'M':
                printMqttInfo();
                break;
            case 'b':
            case 'B':
                printSystemBenchmark();
                break;
            case 'r':
            case 'R':
                clearEmergencyIncident();
                setFatigueDataMode(FATIGUE_MODE_SIMULATED);
                setVirtualActivityMode(VIRT_MODE_HARDWARE_MPU);
                setVirtualBleScenario(BLE_SIM_POT_CONTROL);
                Serial.println("[TEST] Sistem di-reset ke NORMAL (Kontrol Canvas).");
                break;
            default:
                printTestMenu();
                break;
        }
    }
}

void setup() {
    Serial.begin(SERIAL_BAUD_RATE);
    delay(500);

    Serial.println("======================================================");
    Serial.println("SAFEWORK - Tahap 9 (Edge ML Fatigue & System Benchmark)");
    Serial.printf("Device: %s | Worker: %s | Source: %s\n",
                  DEVICE_ID, WORKER_ID, DATA_SOURCE_LABEL);
    Serial.println("======================================================");

    if (!initDataManager()) {
        Serial.println("[FATAL] Gagal menginisialisasi Data Manager!");
        while (true) { delay(1000); }
    }

    initMPU6050Sensor();
    initMAX30102Sensor();
    initTFTDisplay();
    initFallDetection();
    initEmergencySystem();
    setEmergencyMqttConsumerActive(true);
    initFatigueMonitoring();
    initBleScanner();
    initMqttManager();

    startSensorTask();
    startFallDetectionTask();
    startEmergencyTask();
    startFatigueTask();
    startBleTask();
    startMqttTask();
    startDisplayTask();

    Serial.println("[RTOS] Seluruh 7 FreeRTOS Tasks + Edge ML Engine aktif!");
    printTestMenu();
}

void loop() {
    handleSerialCommand();
    vTaskDelay(pdMS_TO_TICKS(100));
}