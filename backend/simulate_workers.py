"""
Simulator Multi-Worker (SAFEWORK-02 & SAFEWORK-03)
Menggunakan namespace unik 'safework-k3-simulasi' agar aman dijalankan pada broker publik.
"""

import json
import math
import time
import uuid
import paho.mqtt.client as mqtt

MQTT_BROKER = "broker.hivemq.com"
MQTT_PORT = 1883
MQTT_NAMESPACE = "safework-k3-simulasi"

WORKERS = {
    "SAFEWORK-02": {
        "worker_id": "WORKER-002",
        "zone": "SAFE-B",
        "zone_name": "Warehouse",
        "base_hr": 84.0,
        "emergency_status": "INACTIVE",
    },
    "SAFEWORK-03": {
        "worker_id": "WORKER-003",
        "zone": "SAFE-C",
        "zone_name": "Assembly",
        "base_hr": 128.0,
        "emergency_status": "INACTIVE",
    },
}


def on_connect(client, userdata, flags, reason_code, properties):
    if reason_code == 0:
        print(
            f"[SIM-FLEET] Terhubung ke broker MQTT ({MQTT_NAMESPACE}). Mengirim telemetri SAFEWORK-02 & SAFEWORK-03..."
        )
        for dev_id in WORKERS:
            client.publish(f"{MQTT_NAMESPACE}/{dev_id}/status", "ONLINE", qos=1, retain=True)
            client.subscribe(f"{MQTT_NAMESPACE}/{dev_id}/command")


def on_message(client, userdata, msg):
    parts = msg.topic.split("/")
    if len(parts) == 3 and parts[0] == MQTT_NAMESPACE and parts[2] == "command":
        dev_id = parts[1]
        data = json.loads(msg.payload.decode("utf-8"))
        cmd = data.get("cmd", "")
        print(f"[SIM-FLEET] [{dev_id}] Menerima perintah dari Dashboard: {cmd}")
        if dev_id in WORKERS:
            if cmd == "SILENCE" and WORKERS[dev_id]["emergency_status"] == "ACTIVE":
                WORKERS[dev_id]["emergency_status"] = "SILENCED"
            elif cmd == "CLEAR":
                WORKERS[dev_id]["emergency_status"] = "INACTIVE"


def main():
    client = mqtt.Client(
        callback_api_version=mqtt.CallbackAPIVersion.VERSION2,
        client_id=f"SAFEWORK-SIM-FLEET-{uuid.uuid4().hex[:6].upper()}",
    )
    client.on_connect = on_connect
    client.on_message = on_message
    client.connect(MQTT_BROKER, MQTT_PORT, keepalive=60)
    client.loop_start()

    tick = 0
    try:
        while True:
            ts_ms = int(time.time() * 1000) & 0xFFFFFFFF
            for idx, (dev_id, cfg) in enumerate(WORKERS.items()):
                hr = cfg["base_hr"] + 3.5 * math.sin((tick + idx) * 0.4)
                is_fatigued = dev_id == "SAFEWORK-03" and tick >= 5
                fatigue_status = "HIGH" if is_fatigued else "LOW"
                fatigue_score = 0.84 if is_fatigued else 0.18

                if dev_id == "SAFEWORK-02" and tick == 12 and cfg["emergency_status"] == "INACTIVE":
                    cfg["emergency_status"] = "ACTIVE"
                    alert_payload = {
                        "device_id": dev_id,
                        "worker_id": cfg["worker_id"],
                        "data_source": "SIMULATED",
                        "event_type": "EMERGENCY_TRIGGERED",
                        "reason": "MANUAL_SOS",
                        "emergency_status": "ACTIVE",
                        "zone": cfg["zone"],
                        "heart_rate": round(hr, 1),
                        "acc_mag": 9.82,
                        "timestamp_ms": ts_ms,
                    }
                    client.publish(f"{MQTT_NAMESPACE}/{dev_id}/alert", json.dumps(alert_payload))
                    print(f"[SIM-FLEET] [{dev_id}] Mengirim alert darurat SOS!")

                if cfg["emergency_status"] in ("ACTIVE", "SILENCED"):
                    safety = "DANGER"
                elif fatigue_status == "HIGH":
                    safety = "WARNING"
                else:
                    safety = "SAFE"

                tel_payload = {
                    "device_id": dev_id,
                    "worker_id": cfg["worker_id"],
                    "data_source": "SIMULATED",
                    "heart_rate": round(hr, 1),
                    "acc_mag": 9.85,
                    "gyro_mag": 0.14,
                    "zone": cfg["zone"],
                    "zone_name": cfg["zone_name"],
                    "rssi": -64 - idx * 3,
                    "beacon_visible": True,
                    "fall_status": "NORMAL",
                    "fatigue_status": fatigue_status,
                    "fatigue_score": fatigue_score,
                    "model_type": "EDGE_RF",
                    "ml_infer_us": 26,
                    "emergency_status": cfg["emergency_status"],
                    "safety_status": safety,
                    "timestamp_ms": ts_ms,
                }
                client.publish(f"{MQTT_NAMESPACE}/{dev_id}/telemetry", json.dumps(tel_payload))

            tick += 1
            time.sleep(2)
    except KeyboardInterrupt:
        print("\n[SIM-FLEET] Menghentikan simulator multi-worker...")
        for dev_id in WORKERS:
            client.publish(f"{MQTT_NAMESPACE}/{dev_id}/status", "OFFLINE", qos=1, retain=True)
        time.sleep(0.5)
        client.loop_stop()
        client.disconnect()


if __name__ == "__main__":
    main()