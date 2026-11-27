#ifndef VIRTUAL_BEACON_H
#define VIRTUAL_BEACON_H

#include <Arduino.h>

enum VirtualBleScenario {
    BLE_SIM_POT_CONTROL = 0, // Ikuti putaran potensiometer ZONE_SEL (D35)
    BLE_SIM_FIXED_SAFE_A,    // Tetap di SAFE-A (Production)
    BLE_SIM_FIXED_SAFE_B,    // Tetap di SAFE-B (Warehouse)
    BLE_SIM_FIXED_SAFE_C,    // Tetap di SAFE-C (Assembly)
    BLE_SIM_AUTO_PATROL,     // Simulasi pekerja berjalan berkeliling A -> B -> C
    BLE_SIM_UNSTABLE_BOUNDARY, // Simulasi fluktuasi RSSI berat di perbatasan A & B
    BLE_SIM_BEACON_LOST      // Simulasi seluruh beacon hilang (out of range)
};

struct RawBeaconReading {
    char beacon_id[16];
    char zone_name[20];
    int raw_rssi;
    bool packet_received;
};

void initVirtualBeacons();
void setVirtualBleScenario(VirtualBleScenario scenario);
VirtualBleScenario getVirtualBleScenario();
void scanVirtualBeacons(RawBeaconReading* outBeacons, int maxCount);

#endif // VIRTUAL_BEACON_H