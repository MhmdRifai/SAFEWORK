#include "mqtt_manager.h"
#include "../utils/data_manager.h"
#include "../safety/emergency.h"
#include "config.h"

#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <string.h>

static WiFiClient espWifiClient;
static PubSubClient mqttClient(espWifiClient);

static uint32_t lastWifiAttemptMs = 0;
static uint32_t lastMqttAttemptMs = 0;
static uint32_t lastTelemetryPubMs = 0;
static char mqttClientId[40];
static char lastPublishedFatigue[16] = "LOW";

// Callback ketika menerima pesan perintah dari Dashboard / Supervisor
static void onMqttMessageReceived(char* topic, byte* payload, unsigned int length) {
    char msgBuf[192];
    unsigned int copyLen = (length < sizeof(msgBuf) - 1) ? length : (sizeof(msgBuf) - 1);
    memcpy(msgBuf, payload, copyLen);
    msgBuf[copyLen] = '\0';

    Serial.printf("[MQTT-RX] Topik=%s | Payload=%s\n", topic, msgBuf);

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, msgBuf);
    if (!err) {
        const char* cmd = doc["cmd"] | "";
        if (strcasecmp(cmd, "SILENCE") == 0) {
            Serial.println("[MQTT-CMD] Perintah jarak jauh: SILENCE alarm.");
            silenceEmergencyAlarm();
        } else if (strcasecmp(cmd, "CLEAR") == 0) {
            Serial.println("[MQTT-CMD] Perintah jarak jauh: CLEAR incident.");
            clearEmergencyIncident();
        } else if (strcasecmp(cmd, "PING") == 0) {
            Serial.println("[MQTT-CMD] PING diterima dari server.");
        }
    } else {
        // Dukungan teks polos sederhana ("SILENCE" / "CLEAR")
        if (strcasecmp(msgBuf, "SILENCE") == 0) {
            silenceEmergencyAlarm();
        } else if (strcasecmp(msgBuf, "CLEAR") == 0) {
            clearEmergencyIncident();
        }
    }
}

void initMqttManager() {
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    lastWifiAttemptMs = millis();

    // Buat Client ID unik agar tidak bentrok di public broker
    uint32_t chipSuffix = (uint32_t)(ESP.getEfuseMac() & 0xFFFFFF);
    snprintf(mqttClientId, sizeof(mqttClientId), "%s-%06X", DEVICE_ID, (unsigned int)chipSuffix);

    mqttClient.setServer(MQTT_BROKER, MQTT_PORT);
    mqttClient.setBufferSize(512);
    mqttClient.setCallback(onMqttMessageReceived);

    Serial.printf("[NET] Menghubungkan ke Wi-Fi '%s' (Broker: %s:%d, ClientID: %s)...\n",
                  WIFI_SSID, MQTT_BROKER, MQTT_PORT, mqttClientId);
}

bool isMqttConnected() {
    return mqttClient.connected();
}

void printMqttInfo() {
    Serial.println("\n--- INFORMASI KONEKSI MQTT SAFEWORK ---");
    Serial.printf(" Wi-Fi Status : %s (IP: %s)\n",
                  (WiFi.status() == WL_CONNECTED) ? "CONNECTED" : "DISCONNECTED",
                  WiFi.localIP().toString().c_str());
    Serial.printf(" MQTT Broker  : %s:%d (%s)\n",
                  MQTT_BROKER, MQTT_PORT,
                  mqttClient.connected() ? "ONLINE" : "OFFLINE");
    Serial.printf(" Client ID    : %s\n", mqttClientId);
    Serial.printf(" Telemetry    : %s\n", MQTT_TOPIC_TELEMETRY);
    Serial.printf(" Alert        : %s\n", MQTT_TOPIC_ALERT);
    Serial.printf(" Status (LWT) : %s\n", MQTT_TOPIC_STATUS);
    Serial.printf(" Command (Sub): %s\n", MQTT_TOPIC_COMMAND);
    Serial.println("----------------------------------------\n");
}

static bool ensureNetworkConnectedNonBlocking(uint32_t now) {
    // 1. Cek Wi-Fi tanpa memblokir FreeRTOS task
    if (WiFi.status() != WL_CONNECTED) {
        updateMqttConnectionState(false);
        if (now - lastWifiAttemptMs >= WIFI_CONNECT_TIMEOUT_MS) {
            lastWifiAttemptMs = now;
            Serial.println("[NET] Mencoba menyambung ulang Wi-Fi...");
            WiFi.disconnect();
            WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
        }
        return false;
    }

    // 2. Cek koneksi Broker MQTT tanpa memblokir task lain
    if (!mqttClient.connected()) {
        updateMqttConnectionState(false);
        if (now - lastMqttAttemptMs >= MQTT_RECONNECT_INTERVAL_MS) {
            lastMqttAttemptMs = now;
            Serial.printf("[MQTT] Menyambung ke %s:%d...\n", MQTT_BROKER, MQTT_PORT);

            // Sertakan Last Will & Testament (LWT) "OFFLINE" jika koneksi terputus mendadak
            bool connected = mqttClient.connect(
                mqttClientId,
                MQTT_TOPIC_STATUS,
                1,      // QoS 1
                true,   // Retained
                "OFFLINE"
            );

            if (connected) {
                updateMqttConnectionState(true);
                mqttClient.publish(MQTT_TOPIC_STATUS, "ONLINE", true);
                mqttClient.subscribe(MQTT_TOPIC_COMMAND);
                Serial.printf("[MQTT] TERHUBUNG! Subscribe ke %s\n", MQTT_TOPIC_COMMAND);
            } else {
                Serial.printf("[MQTT] Gagal konek (rc=%d), coba lagi dalam 5 detik (data aman di antrean).\n",
                              mqttClient.state());
            }
        }
        return mqttClient.connected();
    }

    return true;
}

static void publishQueuedAlerts() {
    AlertEvent ev;
    // Kosongkan seluruh alert prioritas yang menunggu di alertQueue
    while (xQueueReceive(alertQueue, &ev, 0) == pdTRUE) {
        JsonDocument doc;
        doc["device_id"] = DEVICE_ID;
        doc["worker_id"] = WORKER_ID;
        doc["data_source"] = DATA_SOURCE_LABEL;
        doc["event_type"] = ev.event_type;
        doc["reason"] = ev.reason;
        doc["emergency_status"] = ev.emergency_status;
        doc["zone"] = ev.zone;
        doc["heart_rate"] = roundf(ev.heart_rate * 10.0f) / 10.0f;
        doc["acc_mag"] = roundf(ev.acc_mag * 100.0f) / 100.0f;
        doc["timestamp_ms"] = ev.timestamp_ms;

        char payload[384];
        serializeJson(doc, payload, sizeof(payload));

        bool ok = mqttClient.publish(MQTT_TOPIC_ALERT, payload);
        Serial.printf("[MQTT-ALERT] (%s) %s\n", ok ? "SENT" : "FAIL", payload);
    }
}

static void publishTelemetrySnapshot(uint32_t now) {
    SystemState snap;
    getSystemStateSnapshot(snap);

    // Kirim juga alert non-darurat jika level fatigue baru saja naik menjadi HIGH
    if (strcmp(snap.fatigue_status, "HIGH") == 0 && strcmp(lastPublishedFatigue, "HIGH") != 0) {
        JsonDocument fDoc;
        fDoc["device_id"] = snap.device_id;
        fDoc["worker_id"] = snap.worker_id;
        fDoc["data_source"] = snap.data_source;
        fDoc["event_type"] = "FATIGUE_WARNING";
        fDoc["fatigue_status"] = snap.fatigue_status;
        fDoc["fatigue_score"] = roundf(snap.fatigue_score * 100.0f) / 100.0f;
        fDoc["heart_rate"] = roundf(snap.heart_rate * 10.0f) / 10.0f;
        fDoc["zone"] = snap.zone;
        fDoc["timestamp_ms"] = now;

        char fPayload[320];
        serializeJson(fDoc, fPayload, sizeof(fPayload));
        mqttClient.publish(MQTT_TOPIC_ALERT, fPayload);
        Serial.printf("[MQTT-ALERT] Fatigue Warning dikirim -> %s\n", fPayload);
    }
    strncpy(lastPublishedFatigue, snap.fatigue_status, sizeof(lastPublishedFatigue) - 1);

// Bangun JSON Telemetri Utama
    JsonDocument doc;
    doc["device_id"] = snap.device_id;
    doc["worker_id"] = snap.worker_id;
    doc["data_source"] = snap.data_source;
    doc["heart_rate"] = roundf(snap.heart_rate * 10.0f) / 10.0f;
    doc["acc_mag"] = roundf(snap.acc_mag * 100.0f) / 100.0f;
    doc["gyro_mag"] = roundf(snap.gyro_mag * 100.0f) / 100.0f;
    doc["zone"] = snap.zone;
    doc["zone_name"] = snap.zone_name;
    doc["rssi"] = snap.rssi;
    doc["beacon_visible"] = snap.beacon_visible;
    doc["fall_status"] = snap.fall_status;
    doc["fatigue_status"] = snap.fatigue_status;
    doc["fatigue_score"] = roundf(snap.fatigue_score * 100.0f) / 100.0f;
    doc["model_type"] = snap.model_type;
    doc["ml_infer_us"] = snap.ml_infer_us;
    doc["emergency_status"] = snap.emergency_status;
    doc["safety_status"] = snap.safety_status;
    doc["timestamp_ms"] = now;

    char payload[512];
    serializeJson(doc, payload, sizeof(payload));

    bool ok = mqttClient.publish(MQTT_TOPIC_TELEMETRY, payload);
    Serial.printf("[MQTT-PUB] (%s) %s\n", ok ? "OK" : "ERR", payload);
}

void processMqttLoop() {
    uint32_t now = millis();

    if (!ensureNetworkConnectedNonBlocking(now)) {
        return;
    }

    // Proses paket masuk (subscribe command) & keepalive broker
    mqttClient.loop();

    // 1. Prioritas Utama: Kirim segera setiap alert darurat di antrean
    publishQueuedAlerts();

    // 2. Telemetri Rutin: Kirim setiap MQTT_TELEMETRY_INTERVAL_MS (2 detik)
    if (now - lastTelemetryPubMs >= MQTT_TELEMETRY_INTERVAL_MS) {
        lastTelemetryPubMs = now;
        publishTelemetrySnapshot(now);
    }
}