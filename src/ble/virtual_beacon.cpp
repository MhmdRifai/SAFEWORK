#include "virtual_beacon.h"
#include "pins.h"
#include "simulation_config.h"
#include <string.h>
#include <math.h>

static VirtualBleScenario currentScenario = BLE_SIM_POT_CONTROL;
static uint32_t scenarioStartMs = 0;

void initVirtualBeacons() {
    currentScenario = BLE_SIM_POT_CONTROL;
    scenarioStartMs = millis();
}

void setVirtualBleScenario(VirtualBleScenario scenario) {
    currentScenario = scenario;
    scenarioStartMs = millis();
}

VirtualBleScenario getVirtualBleScenario() {
    return currentScenario;
}

// Menghasilkan noise/fluktuasi RSSI realistis (-4 dBm s/d +4 dBm, atau lebih besar saat mode unstable)
static int generateRssiNoise(int amplitude) {
    return random(-amplitude, amplitude + 1);
}

void scanVirtualBeacons(RawBeaconReading* outBeacons, int maxCount) {
    if (maxCount < 3) return;

    strncpy(outBeacons[0].beacon_id, "SAFE-A", sizeof(outBeacons[0].beacon_id) - 1);
    strncpy(outBeacons[0].zone_name, "Production", sizeof(outBeacons[0].zone_name) - 1);

    strncpy(outBeacons[1].beacon_id, "SAFE-B", sizeof(outBeacons[1].beacon_id) - 1);
    strncpy(outBeacons[1].zone_name, "Warehouse", sizeof(outBeacons[1].zone_name) - 1);

    strncpy(outBeacons[2].beacon_id, "SAFE-C", sizeof(outBeacons[2].beacon_id) - 1);
    strncpy(outBeacons[2].zone_name, "Assembly", sizeof(outBeacons[2].zone_name) - 1);

    // Default sinyal lemah di latar belakang
    int rssiA = -88;
    int rssiB = -89;
    int rssiC = -90;
    int noiseAmp = 3;
    bool dropPackets = false;

    uint32_t elapsedSec = (millis() - scenarioStartMs) / 1000;

    if (currentScenario == BLE_SIM_POT_CONTROL && SIM_USE_POT_ZONE == 1) {
        int adc = analogRead(PIN_SIM_ZONE_POT); // 0 - 4095
        if (adc < 1100) {
            // Area SAFE-A (Production)
            rssiA = -60; rssiB = -82; rssiC = -88;
        } else if (adc < 2300) {
            // Area SAFE-B (Warehouse)
            rssiA = -81; rssiB = -61; rssiC = -83;
        } else if (adc < 3500) {
            // Area SAFE-C (Assembly)
            rssiA = -89; rssiB = -80; rssiC = -59;
        } else {
            // Paling kanan: Pekerja keluar jangkauan seluruh beacon
            dropPackets = true;
        }
    } else if (currentScenario == BLE_SIM_FIXED_SAFE_A) {
        rssiA = -61; rssiB = -83; rssiC = -89;
    } else if (currentScenario == BLE_SIM_FIXED_SAFE_B) {
        rssiA = -82; rssiB = -60; rssiC = -84;
    } else if (currentScenario == BLE_SIM_FIXED_SAFE_C) {
        rssiA = -90; rssiB = -82; rssiC = -58;
    } else if (currentScenario == BLE_SIM_AUTO_PATROL) {
        // Siklus 36 detik: 0-9s SAFE-A, 10-19s SAFE-B, 20-29s SAFE-C, 30-35s Lost
        uint32_t phase = elapsedSec % 36;
        if (phase < 10) {
            rssiA = -60; rssiB = -84; rssiC = -90;
        } else if (phase < 20) {
            rssiA = -83; rssiB = -61; rssiC = -84;
        } else if (phase < 30) {
            rssiA = -90; rssiB = -83; rssiC = -59;
        } else {
            dropPackets = true;
        }
    } else if (currentScenario == BLE_SIM_UNSTABLE_BOUNDARY) {
        // Pekerja diam di dekat SAFE-A (-71 dBm) dengan gangguan pantulan kuat dari SAFE-B (-73 dBm)
        rssiA = -71;
        rssiB = -73;
        rssiC = -88;
        noiseAmp = 7; // Fluktuasi ekstrem ±7 dBm untuk menguji filter & hysteresis
    } else if (currentScenario == BLE_SIM_BEACON_LOST) {
        dropPackets = true;
    }

    int bases[3] = { rssiA, rssiB, rssiC };
    for (int i = 0; i < 3; i++) {
        if (dropPackets) {
            outBeacons[i].raw_rssi = -105;
            outBeacons[i].packet_received = false;
        } else {
            // Simulasi sesekali packet drop 10% pada beacon jauh
            bool intermittentDrop = (bases[i] < -85) && (random(0, 10) == 0);
            outBeacons[i].packet_received = !intermittentDrop;
            outBeacons[i].raw_rssi = intermittentDrop ? -100 : (bases[i] + generateRssiNoise(noiseAmp));
        }
    }
}