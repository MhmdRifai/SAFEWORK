#include "mpu6050_sensor.h"
#include "virtual_sensor.h"
#include "pins.h"
#include "simulation_config.h"

#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <math.h>

static Adafruit_MPU6050 mpu;
static bool hardwareReady = false;

bool initMPU6050Sensor() {
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);

    if (mpu.begin(I2C_ADDR_MPU6050, &Wire)) {
        mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
        mpu.setGyroRange(MPU6050_RANGE_500_DEG);
        mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);
        hardwareReady = true;
        return true;
    }

    hardwareReady = false;
    return false;
}

bool readMPU6050Sample(SensorSample& sample) {
    float ax = 0.0f, ay = 0.0f, az = 9.81f;
    float gx = 0.0f, gy = 0.0f, gz = 0.0f;

    // Jika tidak sedang menjalankan skenario virtual override, baca dari MPU6050 Wokwi
    if (!isVirtualMotionOverrideActive() && hardwareReady) {
        if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(15)) == pdTRUE) {
            sensors_event_t a, g, temp;
            mpu.getEvent(&a, &g, &temp);
            xSemaphoreGive(i2cMutex);

            ax = a.acceleration.x;
            ay = a.acceleration.y;
            az = a.acceleration.z;
            gx = g.gyro.x;
            gy = g.gyro.y;
            gz = g.gyro.z;
        } else {
            return false;
        }
    } else {
        readVirtualMPU6050(ax, ay, az, gx, gy, gz);
    }

    sample.acc_x = ax;
    sample.acc_y = ay;
    sample.acc_z = az;
    sample.acc_mag = sqrtf(ax * ax + ay * ay + az * az);

    sample.gyro_x = gx;
    sample.gyro_y = gy;
    sample.gyro_z = gz;
    sample.gyro_mag = sqrtf(gx * gx + gy * gy + gz * gz);

    sample.timestamp_ms = millis();
    return true;
}