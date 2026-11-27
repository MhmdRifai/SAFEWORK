#include "sensor_task.h"
#include "../utils/data_manager.h"
#include "../sensors/mpu6050_sensor.h"
#include "../sensors/max30102_sensor.h"

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

static void sensorTaskLoop(void* pvParameters) {
    // Periode 20 ms = 50 Hz untuk akuisisi gerakan presisi
    const TickType_t xFrequency = pdMS_TO_TICKS(20);
    TickType_t xLastWakeTime = xTaskGetTickCount();

    uint8_t dividerCounter = 0;

    for (;;) {
        // 1. Baca MPU6050 (50 Hz)
        SensorSample sample;
        if (readMPU6050Sample(sample)) {
            updateMotionState(sample);

            // Kirim ke fallQueue secara non-blocking; jika penuh, buang sampel terlama
            if (uxQueueSpacesAvailable(fallQueue) == 0) {
                SensorSample discarded;
                xQueueReceive(fallQueue, &discarded, 0);
            }
            xQueueSend(fallQueue, &sample, 0);
        }

        // 2. Baca MAX30102 Virtual setiap 25 siklus (25 * 20 ms = 500 ms / 2 Hz)
        dividerCounter++;
        if (dividerCounter >= 25) {
            dividerCounter = 0;
            float hr = 0.0f;
            int32_t ir = 0, red = 0;
            if (readMAX30102Data(hr, ir, red)) {
                updateCardiacState(hr, ir, red);
            }
        }

        // Tunggu tepat sampai siklus 20 ms berikutnya (tidak blocking task lain)
        vTaskDelayUntil(&xLastWakeTime, xFrequency);
    }
}

void startSensorTask() {
    xTaskCreatePinnedToCore(
        sensorTaskLoop,   // Fungsi task
        "TaskSensor",     // Nama task untuk debugging
        4096,             // Ukuran stack (bytes)
        NULL,             // Parameter
        3,                // Prioritas tinggi (3)
        NULL,             // Handle
        1                 // Jalankan di Core 1 (APP_CPU)
    );
}