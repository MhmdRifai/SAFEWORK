#include "display_task.h"
#include "../utils/data_manager.h"
#include "../display/tft_display.h"

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

static void displayTaskLoop(void* pvParameters) {
    // Periode 500 ms = 2 Hz agar tampilan halus dan tidak membebani SPI
    const TickType_t xFrequency = pdMS_TO_TICKS(500);
    TickType_t xLastWakeTime = xTaskGetTickCount();

    uint8_t logDivider = 0;

    for (;;) {
        SystemState snapshot;
        getSystemStateSnapshot(snapshot);

        // Render layar TFT berdasarkan snapshot terbaru
        renderDashboardScreen(snapshot);

        // Cetak log ringkasan + kesehatan memori FreeRTOS setiap 2 detik (4 * 500 ms)
        logDivider++;
        if (logDivider >= 4) {
            logDivider = 0;
            UBaseType_t stackRemaining = uxTaskGetStackHighWaterMark(NULL);
            Serial.printf("[RTOS] HR=%.1f BPM | AccMag=%.2f m/s2 | Zone=%s | Status=%s | FreeHeap=%u B | DispStackMin=%u B\n",
                          snapshot.heart_rate, snapshot.acc_mag, snapshot.zone,
                          snapshot.safety_status, ESP.getFreeHeap(), (unsigned int)stackRemaining);
        }

        vTaskDelayUntil(&xLastWakeTime, xFrequency);
    }
}

void startDisplayTask() {
    xTaskCreatePinnedToCore(
        displayTaskLoop,  // Fungsi task
        "TaskDisplay",    // Nama task
        4096,             // Ukuran stack (bytes)
        NULL,             // Parameter
        1,                // Prioritas rendah (1) agar tidak mengganggu sensor
        NULL,             // Handle
        1                 // Jalankan di Core 1 (APP_CPU)
    );
}