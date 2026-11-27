#include "max30102_sensor.h"
#include "virtual_sensor.h"
#include "simulation_config.h"

bool initMAX30102Sensor() {
    initVirtualSensor();
    return true;
}

bool readMAX30102Data(float& heartRate, int32_t& irValue, int32_t& redValue) {
    if (SIM_USE_VIRTUAL_MAX) {
        readVirtualMAX30102(heartRate, irValue, redValue);
        return true;
    }
    return false;
}