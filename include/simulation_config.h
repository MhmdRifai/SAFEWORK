#ifndef SIMULATION_CONFIG_H
#define SIMULATION_CONFIG_H

// Pengaturan mode virtual sensor (1 = Virtual/Simulasi, 0 = Hardware fisik)
#define SIM_USE_VIRTUAL_MPU         0   // 0 = pakai wokwi-mpu6050 di Wokwi
#define SIM_USE_VIRTUAL_MAX         1   // 1 = MAX30102 virtual
#define SIM_USE_POT_HR              1   // 1 = atur HR manual lewat potensiometer D34
#define SIM_USE_VIRTUAL_BLE         1   // 1 = BLE Beacon virtual
#define SIM_USE_POT_ZONE            1   // 1 = atur posisi zona lewat potensiometer D35

// Parameter baseline simulasi fisiologis & zona
#define SIM_BASELINE_HR             78.0f
#define SIM_DEFAULT_ZONE            "SAFE-A"
#define SIM_DEFAULT_ZONE_NAME       "Production"
#define SIM_DEFAULT_RSSI            -62

// --- Konfigurasi Threshold Fall Detection ---
#define FALL_FREEFALL_THRESHOLD     4.5f    // m/s^2
#define FALL_FREEFALL_MIN_MS        60      // ms
#define FALL_IMPACT_THRESHOLD       22.0f   // m/s^2
#define FALL_IMPACT_WINDOW_MS       600     // ms
#define FALL_IMMOBILITY_TIME_MS     2000    // ms
#define FALL_IMMOBILITY_TOLERANCE   2.0f    // m/s^2
#define FALL_IMMOBILITY_GYRO_MAX    0.8f    // rad/s
#define FALL_WALKING_THRESHOLD      11.5f   // m/s^2
#define FALL_SUDDEN_THRESHOLD       18.0f   // m/s^2

// --- Konfigurasi Fatigue Monitoring & Edge ML ---
#define FATIGUE_WINDOW_SIZE         10
#define FATIGUE_USE_EDGE_ML         1       // 1 = Edge Random Forest Ensemble, 0 = Heuristic Baseline
#define FATIGUE_SCORE_MODERATE      0.45f
#define FATIGUE_SCORE_HIGH          0.75f

// --- Konfigurasi BLE Zone Localization ---
#define BLE_BEACON_COUNT            3
#define BLE_EMA_ALPHA               0.35f
#define BLE_HYSTERESIS_DBM          6.0f
#define BLE_MIN_VALID_RSSI          -92.0f
#define BLE_LOST_TIMEOUT_MS         4000

// --- Konfigurasi Emergency Alert System ---
#define BTN_DEBOUNCE_MS             50
#define EMERGENCY_CLEAR_HOLD_MS     2000
#define ALARM_PULSE_INTERVAL_MS     300

#endif // SIMULATION_CONFIG_H