#ifndef MPU6050_SENSOR_H
#define MPU6050_SENSOR_H

#include "../utils/data_manager.h"

bool initMPU6050Sensor();
bool readMPU6050Sample(SensorSample& sample);

#endif // MPU6050_SENSOR_Hx