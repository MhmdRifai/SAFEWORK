#include "mqtt_task.h"
#include "../comms/mqtt_manager.h"

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

static void mqttTaskLoop(void* pvParameters) {
    // Siklus 100 ms (10 Hz) agar alert darurat & perintah masuk segera diproses
    const TickType_t xFrequency = pdMS_TO_TICKS(100);
    TickType_t xLastWakeTime = xTaskGetTickCount();

    for (;;) {
        processMqttLoop();
        vTaskDelayUntil(&xLastWakeTime, xFrequency);
    }
}

void startMqttTask() {
    xTaskCreatePinnedToCore(
        mqttTaskLoop,
        "TaskMQTT",
        6144,   // Stack 6 KB untuk Wi-Fi + PubSubClient + ArduinoJson
        NULL,
        2,      // Prioritas sedang (2)
        NULL,
        0       // Core 0 (PRO_CPU) bersama stack Wi-Fi/BLE
    );
}