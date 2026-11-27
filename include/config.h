#ifndef CONFIG_H
#define CONFIG_H

// --- Identitas Perangkat & Sumber Data ---
#define SERIAL_BAUD_RATE            115200
#define DEVICE_ID                   "SAFEWORK-01"
#define WORKER_ID                   "WORKER-001"
#define DATA_SOURCE_LABEL           "SIMULATED"

// --- Konfigurasi Wi-Fi (Default Virtual Wi-Fi Wokwi) ---
#define WIFI_SSID                   "Wokwi-GUEST"
#define WIFI_PASSWORD               ""
#define WIFI_CONNECT_TIMEOUT_MS     10000

// --- Konfigurasi MQTT Broker & Namespace Unik ---
#define MQTT_BROKER                 "broker.hivemq.com"
#define MQTT_PORT                   1883
#define MQTT_NAMESPACE              "safework-k3-simulasi"
#define MQTT_RECONNECT_INTERVAL_MS  5000
#define MQTT_TELEMETRY_INTERVAL_MS  2000

// --- Topik MQTT SAFEWORK ---
#define MQTT_TOPIC_TELEMETRY        MQTT_NAMESPACE "/" DEVICE_ID "/telemetry"
#define MQTT_TOPIC_ALERT            MQTT_NAMESPACE "/" DEVICE_ID "/alert"
#define MQTT_TOPIC_STATUS           MQTT_NAMESPACE "/" DEVICE_ID "/status"
#define MQTT_TOPIC_COMMAND          MQTT_NAMESPACE "/" DEVICE_ID "/command"

#endif // CONFIG_H