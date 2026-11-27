#ifndef MQTT_MANAGER_H
#define MQTT_MANAGER_H

#include <Arduino.h>

void initMqttManager();
void processMqttLoop();
bool isMqttConnected();
void printMqttInfo();

#endif // MQTT_MANAGER_H