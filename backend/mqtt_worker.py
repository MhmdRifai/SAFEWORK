import asyncio
import json
import threading
import uuid
from datetime import datetime, timezone
from typing import Any, Callable, Coroutine, Dict, List, Optional

import paho.mqtt.client as mqtt
from database import get_latest_per_device, insert_alert, insert_telemetry

MQTT_BROKER = "broker.hivemq.com"
MQTT_PORT = 1883
MQTT_NAMESPACE = "safework-k3-simulasi"

# Wildcard single-level '+' menangkap seluruh device_id (SAFEWORK-01, SAFEWORK-02, dst.)
TOPIC_SUB_TELEMETRY = f"{MQTT_NAMESPACE}/+/telemetry"
TOPIC_SUB_ALERT = f"{MQTT_NAMESPACE}/+/alert"
TOPIC_SUB_STATUS = f"{MQTT_NAMESPACE}/+/status"


def _now_str() -> str:
    return datetime.now(timezone.utc).astimezone().strftime("%Y-%m-%d %H:%M:%S")


class SafeworkMqttWorker:
    def __init__(self) -> None:
        client_id = f"SAFEWORK-BACKEND-{uuid.uuid4().hex[:6].upper()}"
        self.client = mqtt.Client(
            callback_api_version=mqtt.CallbackAPIVersion.VERSION2,
            client_id=client_id,
        )
        self.client.on_connect = self._on_connect
        self.client.on_disconnect = self._on_disconnect
        self.client.on_message = self._on_message

        self.broker_connected: bool = False
        self._devices_lock = threading.Lock()
        self.devices: Dict[str, Dict[str, Any]] = {}

        self._loop: Optional[asyncio.AbstractEventLoop] = None
        self._broadcast_coro: Optional[Callable[[Dict[str, Any]], Coroutine[Any, Any, None]]] = None

    def hydrate_from_db(self) -> None:
        """Memuat daftar perangkat yang pernah tercatat di SQLite saat server dinyalakan."""
        rows = get_latest_per_device()
        with self._devices_lock:
            for r in rows:
                dev_id = r["device_id"]
                self.devices[dev_id] = {
                    "device_id": dev_id,
                    "worker_id": r.get("worker_id", "UNKNOWN"),
                    "device_status": "OFFLINE",
                    "last_seen": r.get("received_at", "-"),
                    "latest_telemetry": r,
                }

    def attach_event_loop(
        self,
        loop: asyncio.AbstractEventLoop,
        broadcast_coro: Callable[[Dict[str, Any]], Coroutine[Any, Any, None]],
    ) -> None:
        self._loop = loop
        self._broadcast_coro = broadcast_coro

    def _emit_ws(self, message: Dict[str, Any]) -> None:
        if self._loop and self._broadcast_coro:
            asyncio.run_coroutine_threadsafe(self._broadcast_coro(message), self._loop)

    def _ensure_device_locked(self, device_id: str, worker_id: Optional[str] = None) -> Dict[str, Any]:
        if device_id not in self.devices:
            self.devices[device_id] = {
                "device_id": device_id,
                "worker_id": worker_id or f"WORKER-{device_id.split('-')[-1]}",
                "device_status": "ONLINE",
                "last_seen": _now_str(),
                "latest_telemetry": None,
            }
        elif worker_id:
            self.devices[device_id]["worker_id"] = worker_id
        return self.devices[device_id]

    def get_all_devices(self) -> List[Dict[str, Any]]:
        with self._devices_lock:
            return [self.devices[k] for k in sorted(self.devices.keys())]

    def get_device(self, device_id: str) -> Optional[Dict[str, Any]]:
        with self._devices_lock:
            return self.devices.get(device_id)

    def _on_connect(self, client, userdata, flags, reason_code, properties) -> None:
        if reason_code == 0:
            self.broker_connected = True
            print(f"[MQTT-BACKEND] Terhubung ke {MQTT_BROKER}:{MQTT_PORT}")
            client.subscribe(TOPIC_SUB_TELEMETRY)
            client.subscribe(TOPIC_SUB_ALERT)
            client.subscribe(TOPIC_SUB_STATUS)
            print(
                f"[MQTT-BACKEND] Multi-Worker Wildcard Subscribe aktif: {MQTT_NAMESPACE}/+/telemetry, alert, status"
            )
        else:
            self.broker_connected = False
            print(f"[MQTT-BACKEND] Gagal konek broker (rc={reason_code})")

    def _on_disconnect(self, client, userdata, disconnect_flags, reason_code, properties) -> None:
        self.broker_connected = False
        print(f"[MQTT-BACKEND] Koneksi broker terputus (rc={reason_code}), auto-reconnect berjalan...")

    def _on_message(self, client, userdata, msg) -> None:
        parts = msg.topic.split("/")
        if len(parts) != 3 or parts[0] != MQTT_NAMESPACE:
            return

        topic_device_id = parts[1]
        channel = parts[2]
        raw_text = msg.payload.decode("utf-8", errors="replace").strip()

        if channel == "status":
            with self._devices_lock:
                entry = self._ensure_device_locked(topic_device_id)
                entry["device_status"] = raw_text
                entry["last_seen"] = _now_str()
            print(f"[DEVICE-STATUS] {topic_device_id} -> {raw_text}")
            self._emit_ws(
                {
                    "type": "status",
                    "device_id": topic_device_id,
                    "device_status": raw_text,
                }
            )
            return

        try:
            payload = json.loads(raw_text)
        except json.JSONDecodeError:
            print(f"[WARN] Payload JSON tidak valid dari {msg.topic}: {raw_text}")
            return

        payload["device_id"] = payload.get("device_id") or topic_device_id
        device_id = payload["device_id"]

        if channel == "telemetry":
            saved = insert_telemetry(payload)
            with self._devices_lock:
                entry = self._ensure_device_locked(device_id, saved["worker_id"])
                entry["device_status"] = "ONLINE"
                entry["last_seen"] = saved["received_at"]
                entry["latest_telemetry"] = saved

            self._emit_ws(
                {
                    "type": "telemetry",
                    "device_id": device_id,
                    "device_status": "ONLINE",
                    "data": saved,
                }
            )
        elif channel == "alert":
            saved_alert = insert_alert(payload)
            with self._devices_lock:
                entry = self._ensure_device_locked(device_id, saved_alert["worker_id"])
                entry["device_status"] = "ONLINE"
                entry["last_seen"] = saved_alert["received_at"]

            print(
                f"[ALERT-RX] [{device_id}] {saved_alert['event_type']} | Reason={saved_alert['reason']} | Zone={saved_alert['zone']}"
            )
            self._emit_ws(
                {
                    "type": "alert",
                    "device_id": device_id,
                    "data": saved_alert,
                }
            )

    def start(self) -> None:
        self.client.connect_async(MQTT_BROKER, MQTT_PORT, keepalive=60)
        self.client.loop_start()

    def stop(self) -> None:
        self.client.loop_stop()
        self.client.disconnect()

    def send_command(self, device_id: str, cmd: str) -> List[str]:
        """Mengirim perintah ke satu perangkat spesifik atau ke seluruh perangkat ('ALL')."""
        if not self.broker_connected:
            return []

        targets = (
            [d["device_id"] for d in self.get_all_devices()]
            if device_id.upper() == "ALL"
            else [device_id]
        )

        sent_to: List[str] = []
        payload = json.dumps({"cmd": cmd.upper()})
        for target_id in targets:
            topic = f"{MQTT_NAMESPACE}/{target_id}/command"
            info = self.client.publish(topic, payload, qos=1)
            if info.rc == mqtt.MQTT_ERR_SUCCESS:
                sent_to.append(target_id)
                print(f"[MQTT-CMD-TX] Topik={topic} | Payload={payload}")
        return sent_to


mqtt_worker = SafeworkMqttWorker()