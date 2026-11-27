#include "ble_scanner.h"
#include "virtual_beacon.h"
#include "../utils/data_manager.h"
#include "simulation_config.h"
#include <string.h>

struct TrackedBeacon {
    char beacon_id[16];
    char zone_name[20];
    float filtered_rssi;
    uint32_t last_seen_ms;
    bool initialized;
};

static TrackedBeacon tracked[BLE_BEACON_COUNT];
static int activeZoneIndex = 0; // Default mulai di SAFE-A
static bool wasBeaconVisible = true;

void initBleScanner() {
    if (SIM_USE_VIRTUAL_BLE) {
        initVirtualBeacons();
    }

    const char* ids[BLE_BEACON_COUNT] = { "SAFE-A", "SAFE-B", "SAFE-C" };
    const char* names[BLE_BEACON_COUNT] = { "Production", "Warehouse", "Assembly" };

    uint32_t now = millis();
    for (int i = 0; i < BLE_BEACON_COUNT; i++) {
        strncpy(tracked[i].beacon_id, ids[i], sizeof(tracked[i].beacon_id) - 1);
        strncpy(tracked[i].zone_name, names[i], sizeof(tracked[i].zone_name) - 1);
        tracked[i].filtered_rssi = (i == 0) ? (float)SIM_DEFAULT_RSSI : -88.0f;
        tracked[i].last_seen_ms = now;
        tracked[i].initialized = false;
    }

    activeZoneIndex = 0;
    wasBeaconVisible = true;
    updateBleZoneState(tracked[0].beacon_id, tracked[0].zone_name, (int)tracked[0].filtered_rssi, true);
}

void updateBleLocalization() {
    uint32_t now = millis();
    RawBeaconReading readings[BLE_BEACON_COUNT];

    if (SIM_USE_VIRTUAL_BLE) {
        scanVirtualBeacons(readings, BLE_BEACON_COUNT);
    } else {
        // Placeholder untuk implementasi NimBLE / BLEDevice fisik pada tahap hardware
        return;
    }

    // 1. Terapkan Exponential Moving Average (EMA) Filter pada setiap beacon yang diterima
    for (int i = 0; i < BLE_BEACON_COUNT; i++) {
        if (readings[i].packet_received && readings[i].raw_rssi > BLE_MIN_VALID_RSSI) {
            if (!tracked[i].initialized) {
                tracked[i].filtered_rssi = (float)readings[i].raw_rssi;
                tracked[i].initialized = true;
            } else {
                tracked[i].filtered_rssi = (BLE_EMA_ALPHA * (float)readings[i].raw_rssi) +
                                           ((1.0f - BLE_EMA_ALPHA) * tracked[i].filtered_rssi);
            }
            tracked[i].last_seen_ms = now;
        } else {
            // Peluruhan halus nilai RSSI jika paket tidak diterima
            tracked[i].filtered_rssi -= 1.5f;
            if (tracked[i].filtered_rssi < -105.0f) {
                tracked[i].filtered_rssi = -105.0f;
            }
        }
    }

    // 2. Cari kandidat beacon terkuat yang masih aktif (belum melewati timeout)
    int bestIdx = -1;
    float bestRssi = -999.0f;

    for (int i = 0; i < BLE_BEACON_COUNT; i++) {
        bool isFresh = (now - tracked[i].last_seen_ms) <= BLE_LOST_TIMEOUT_MS;
        bool isAboveMin = tracked[i].filtered_rssi >= BLE_MIN_VALID_RSSI;

        if (isFresh && isAboveMin && tracked[i].filtered_rssi > bestRssi) {
            bestRssi = tracked[i].filtered_rssi;
            bestIdx = i;
        }
    }

    // 3. Tangani kondisi seluruh beacon hilang (Out of Zone)
    if (bestIdx == -1) {
        if (wasBeaconVisible) {
            wasBeaconVisible = false;
            Serial.println("[BLE] PERINGATAN: Semua BLE Beacon hilang (OUT_OF_ZONE)!");
        }
        updateBleZoneState("OUT_OF_ZONE", "Lost / Unknown", -100, false);
        return;
    }

    // 4. Tangani kondisi beacon ditemukan kembali setelah sempat hilang
    if (!wasBeaconVisible) {
        wasBeaconVisible = true;
        activeZoneIndex = bestIdx;
        Serial.printf("[BLE] Beacon ditemukan kembali -> Masuk zona %s (%s) | RSSI=%.1f dBm\n",
                      tracked[activeZoneIndex].beacon_id,
                      tracked[activeZoneIndex].zone_name,
                      tracked[activeZoneIndex].filtered_rssi);
    }

    // 5. Terapkan Hysteresis Margin sebelum berpindah dari zona aktif ke zona kandidat
    if (bestIdx != activeZoneIndex) {
        bool currentStillFresh = (now - tracked[activeZoneIndex].last_seen_ms) <= BLE_LOST_TIMEOUT_MS;
        float currentRssi = tracked[activeZoneIndex].filtered_rssi;

        if (!currentStillFresh || (bestRssi - currentRssi) >= BLE_HYSTERESIS_DBM) {
            int oldIdx = activeZoneIndex;
            activeZoneIndex = bestIdx;
            Serial.printf("[BLE] Perpindahan Zona: %s -> %s (%s) | Filtered RSSI=%.1f dBm (margin +%.1f dBm)\n",
                          tracked[oldIdx].beacon_id,
                          tracked[activeZoneIndex].beacon_id,
                          tracked[activeZoneIndex].zone_name,
                          tracked[activeZoneIndex].filtered_rssi,
                          bestRssi - currentRssi);
        }
    }

    updateBleZoneState(tracked[activeZoneIndex].beacon_id,
                       tracked[activeZoneIndex].zone_name,
                       (int)roundf(tracked[activeZoneIndex].filtered_rssi),
                       true);
}