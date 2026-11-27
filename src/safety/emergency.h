#ifndef EMERGENCY_H
#define EMERGENCY_H

#include <Arduino.h>

void initEmergencySystem();
void setEmergencyMqttConsumerActive(bool active);
void triggerEmergencyAlert(const char* reason);
void silenceEmergencyAlarm();
void clearEmergencyIncident();
void startEmergencyTask();

#endif // EMERGENCY_H