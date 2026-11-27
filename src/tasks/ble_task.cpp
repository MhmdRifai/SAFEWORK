#include "ble_task.h"
#include "../ble/ble_scanner.h"

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

static void bleTaskLoop(void* pvParameters) {
    // Pembaruan lokalisasi BLE periodik tiap 1000 ms (1 Hz) di Core 0
    const TickType_t xFrequency = pdMS_TO_TICKS(1000);
    TickType_t xLastWakeTime = xTaskGetTickCount();

    for (;;) {
        updateBleLocalization();
        vTaskDelayUntil(&xLastWakeTime, xFrequency);
    }
}

void startBleTask() {
    xTaskCreatePinnedToCore(
        bleTaskLoop,
        "TaskBLE",
        3072,
        NULL,
        2,      // Prioritas sedang (2)
        NULL,
        0       // Jalankan di Core 0 (PRO_CPU) agar tidak mengganggu sensor di Core 1
    );
}