#ifndef MAX30102_SENSOR_H
#define MAX30102_SENSOR_H

#include <Arduino.h>

bool initMAX30102Sensor();
bool readMAX30102Data(float& heartRate, int32_t& irValue, int32_t& redValue);

#endif // MAX30102_SENSOR_H 