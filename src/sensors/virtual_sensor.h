#ifndef VIRTUAL_SENSOR_H
#define VIRTUAL_SENSOR_H

#include <Arduino.h>

enum VirtualActivityMode {
    VIRT_MODE_HARDWARE_MPU = 0, // Gunakan slider wokwi-mpu6050 secara langsung
    VIRT_MODE_NORMAL,
    VIRT_MODE_WALKING,
    VIRT_MODE_SUDDEN_MOVEMENT,
    VIRT_MODE_FALL_SEQUENCE,
    VIRT_MODE_HIGH_ACTIVITY,    // HR tinggi + gerakan aktif tinggi (kerja fisik normal)
    VIRT_MODE_FATIGUE           // HR tinggi menanjak + gerakan melemah (indikasi kelelahan)
};

void initVirtualSensor();
void setVirtualActivityMode(VirtualActivityMode mode);
VirtualActivityMode getVirtualActivityMode();
bool isVirtualMotionOverrideActive();

void readVirtualMAX30102(float& hr, int32_t& ir, int32_t& red);
void readVirtualMPU6050(float& ax, float& ay, float& az, float& gx, float& gy, float& gz);

#endif // VIRTUAL_SENSOR_H