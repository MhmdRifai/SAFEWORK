import asyncio
import json
import os
import sqlite3
import threading
import time
import uuid
from contextlib import asynccontextmanager
from datetime import datetime, timezone
from pathlib import Path
from typing import Any, Dict, List, Optional

import paho.mqtt.client as mqtt
import uvicorn
from fastapi import FastAPI, HTTPException, Query, WebSocket, WebSocketDisconnect
from fastapi.middleware.cors import CORSMiddleware
from fastapi.responses import FileResponse, JSONResponse
from fastapi.staticfiles import StaticFiles
from pydantic import BaseModel

# ==============================================================================
# KONFIGURASI SISTEM & PATH
# ==============================================================================
BASE_DIR = Path(__file__).resolve().parent
STATIC_DIR = BASE_DIR / "static"
DB_PATH = BASE_DIR / "safework.db"

MQTT_BROKER = os.environ.get("MQTT_BROKER", "broker.hivemq.com")
MQTT_PORT = int(os.environ.get("MQTT_PORT", 1883))
MQTT_NAMESPACE = os.environ.get("MQTT_NAMESPACE", "safework-k3-simulasi")

TOPIC_TELEMETRY = f"{MQTT_NAMESPACE}/+/telemetry"
TOPIC_ALERT = f"{MQTT_NAMESPACE}/+/alert"
TOPIC_STATUS = f"{MQTT_NAMESPACE}/+/status"

DEVICE_OFFLINE_TIMEOUT_SEC = 15.0
MAX_TELEMETRY_ROWS = 3000

# ==============================================================================
# STATE IN-MEMORY & SINKRONISASI THREAD
# ==============================================================================
state_lock = threading.Lock()
db_lock = threading.Lock()

devices_state: Dict[str, Dict[str, Any]] = {}
mqtt_connected: bool = False
main_event_loop: Optional[asyncio.AbstractEventLoop] = None
mqtt_client: Optional[mqtt.Client] = None


def now_iso() -> str:
    return datetime.now(timezone.utc).astimezone().strftime("%Y-%m-%d %H:%M:%S")


# ==============================================================================
# DATABASE SQLITE (THREAD-SAFE)
# ==============================================================================
def init_db() -> None:
    with db_lock:
        conn = sqlite3.connect(DB_PATH, check_same_thread=False)
        try:
            cur = conn.cursor()
            cur.execute(
                """
                CREATE TABLE IF NOT EXISTS telemetry (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    device_id TEXT NOT NULL,
                    worker_id TEXT,
                    data_source TEXT,
                    heart_rate REAL,
                    acc_mag REAL,
                    gyro_mag REAL,
                    zone TEXT,
                    zone_name TEXT,
                    rssi INTEGER,
                    beacon_visible INTEGER,
                    fall_status TEXT,
                    fatigue_status TEXT,
                    fatigue_score REAL,
                    model_type TEXT,
                    ml_infer_us INTEGER,
                    emergency_status TEXT,
                    safety_status TEXT,
                    timestamp_ms INTEGER,
                    created_at TEXT NOT NULL
                )
                """
            )
            cur.execute(
                """
                CREATE TABLE IF NOT EXISTS alerts (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    device_id TEXT NOT NULL,
                    worker_id TEXT,
                    alert_type TEXT,
                    safety_status TEXT,
                    message TEXT,
                    zone TEXT,
                    zone_name TEXT,
                    heart_rate REAL,
                    acc_mag REAL,
                    timestamp_ms INTEGER,
                    created_at TEXT NOT NULL
                )
                """
            )
            cur.execute(
                "CREATE INDEX IF NOT EXISTS idx_telemetry_dev_time ON telemetry(device_id, id DESC)"
            )
            cur.execute(
                "CREATE INDEX IF NOT EXISTS idx_alerts_time ON alerts(id DESC)"
            )
            conn.commit()
        finally:
            conn.close()


def insert_telemetry(data: Dict[str, Any], created_at: str) -> None:
    with db_lock:
        conn = sqlite3.connect(DB_PATH, check_same_thread=False)
        try:
            cur = conn.cursor()
            cur.execute(
                """
                INSERT INTO telemetry (
                    device_id, worker_id, data_source, heart_rate, acc_mag, gyro_mag,
                    zone, zone_name, rssi, beacon_visible, fall_status,
                    fatigue_status, fatigue_score, model_type, ml_infer_us,
                    emergency_status, safety_status, timestamp_ms, created_at
                ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
                """,
                (
                    data.get("device_id", "UNKNOWN"),
                    data.get("worker_id", "WORKER-001"),
                    data.get("data_source", "SIMULATED"),
                    float(data.get("heart_rate", 0.0)),
                    float(data.get("acc_mag", 9.81)),
                    float(data.get("gyro_mag", 0.0)),
                    data.get("zone", "UNKNOWN"),
                    data.get("zone_name", "Unknown"),
                    int(data.get("rssi", -100)),
                    1 if data.get("beacon_visible", True) else 0,
                    data.get("fall_status", "NORMAL"),
                    data.get("fatigue_status", "LOW"),
                    float(data.get("fatigue_score", 0.0)),
                    data.get("model_type", "EDGE_RF"),
                    int(data.get("ml_infer_us", 0)),
                    data.get("emergency_status", "INACTIVE"),
                    data.get("safety_status", "SAFE"),
                    int(data.get("timestamp_ms", 0)),
                    created_at,
                ),
            )
            # Jaga ukuran database tetap ringan untuk cloud hosting
            cur.execute(
                """
                DELETE FROM telemetry
                WHERE id NOT IN (
                    SELECT id FROM telemetry ORDER BY id DESC LIMIT ?
                )
                """,
                (MAX_TELEMETRY_ROWS,),
            )
            conn.commit()
        finally:
            conn.close()


def insert_alert(data: Dict[str, Any], created_at: str) -> int:
    with db_lock:
        conn = sqlite3.connect(DB_PATH, check_same_thread=False)
        try:
            cur = conn.cursor()
            cur.execute(
                """
                INSERT INTO alerts (
                    device_id, worker_id, alert_type, safety_status, message,
                    zone, zone_name, heart_rate, acc_mag, timestamp_ms, created_at
                ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
                """,
                (
                    data.get("device_id", "UNKNOWN"),
                    data.get("worker_id", "WORKER-001"),
                    data.get("alert_type", data.get("type", "EMERGENCY")),
                    data.get("safety_status", "DANGER"),
                    data.get("message", data.get("reason", "Peringatan keselamatan terdeteksi")),
                    data.get("zone", "UNKNOWN"),
                    data.get("zone_name", "Unknown"),
                    float(data.get("heart_rate", 0.0)),
                    float(data.get("acc_mag", 9.81)),
                    int(data.get("timestamp_ms", 0)),
                    created_at,
                ),
            )
            conn.commit()
            return cur.lastrowid or 0
        finally:
            conn.close()


def fetch_recent_telemetry(device_id: Optional[str] = None, limit: int = 50) -> List[Dict[str, Any]]:
    with db_lock:
        conn = sqlite3.connect(DB_PATH, check_same_thread=False)
        conn.row_factory = sqlite3.Row
        try:
            cur = conn.cursor()
            if device_id:
                cur.execute(
                    "SELECT * FROM telemetry WHERE device_id = ? ORDER BY id DESC LIMIT ?",
                    (device_id, limit),
                )
            else:
                cur.execute("SELECT * FROM telemetry ORDER BY id DESC LIMIT ?", (limit,))
            rows = [dict(r) for r in cur.fetchall()]
            rows.reverse()
            return rows
        finally:
            conn.close()


def fetch_recent_alerts(limit: int = 30) -> List[Dict[str, Any]]:
    with db_lock:
        conn = sqlite3.connect(DB_PATH, check_same_thread=False)
        conn.row_factory = sqlite3.Row
        try:
            cur = conn.cursor()
            cur.execute("SELECT * FROM alerts ORDER BY id DESC LIMIT ?", (limit,))
            return [dict(r) for r in cur.fetchall()]
        finally:
            conn.close()


# ==============================================================================
# WEBSOCKET CONNECTION MANAGER
# ==============================================================================
class ConnectionManager:
    def __init__(self) -> None:
        self.active_connections: List[WebSocket] = []

    async def connect(self, websocket: WebSocket) -> None:
        await websocket.accept()
        self.active_connections.append(websocket)

    def disconnect(self, websocket: WebSocket) -> None:
        if websocket in self.active_connections:
            self.active_connections.remove(websocket)

    async def broadcast(self, message: Dict[str, Any]) -> None:
        if not self.active_connections:
            return
        payload_str = json.dumps(message)
        stale: List[WebSocket] = []
        for connection in list(self.active_connections):
            try:
                await connection.send_text(payload_str)
            except Exception:
                stale.append(connection)
        for conn in stale:
            self.disconnect(conn)


ws_manager = ConnectionManager()


def schedule_broadcast(message: Dict[str, Any]) -> None:
    if main_event_loop and main_event_loop.is_running():
        asyncio.run_coroutine_threadsafe(ws_manager.broadcast(message), main_event_loop)


# ==============================================================================
# HELPER METRIK & STATE PERANGKAT
# ==============================================================================
def get_devices_list() -> List[Dict[str, Any]]:
    now_ts = time.time()
    with state_lock:
        result = []
        for dev_id in sorted(devices_state.keys()):
            dev = dict(devices_state[dev_id])
            if dev.get("online") and (now_ts - dev.get("_last_seen_epoch", 0)) > DEVICE_OFFLINE_TIMEOUT_SEC:
                dev["online"] = False
                devices_state[dev_id]["online"] = False
            dev.pop("_last_seen_epoch", None)
            result.append(dev)
        return result


def compute_metrics() -> Dict[str, Any]:
    devices = get_devices_list()
    online_devs = [d for d in devices if d.get("online")]
    safe_count = sum(1 for d in online_devs if d.get("safety_status") == "SAFE")
    warning_count = sum(1 for d in online_devs if d.get("safety_status") == "WARNING")
    danger_count = sum(1 for d in online_devs if d.get("safety_status") == "DANGER")

    hr_values = [float(d["heart_rate"]) for d in online_devs if d.get("heart_rate") is not None]
    infer_values = [int(d["ml_infer_us"]) for d in online_devs if d.get("ml_infer_us")]

    with db_lock:
        conn = sqlite3.connect(DB_PATH, check_same_thread=False)
        try:
            cur = conn.cursor()
            cur.execute("SELECT COUNT(*) FROM telemetry")
            total_telemetry = cur.fetchone()[0]
            cur.execute("SELECT COUNT(*) FROM alerts")
            total_alerts = cur.fetchone()[0]
        finally:
            conn.close()

    return {
        "mqtt_connected": mqtt_connected,
        "namespace": MQTT_NAMESPACE,
        "broker": f"{MQTT_BROKER}:{MQTT_PORT}",
        "total_devices": len(devices),
        "online_devices": len(online_devs),
        "safe_count": safe_count,
        "warning_count": warning_count,
        "danger_count": danger_count,
        "avg_heart_rate": round(sum(hr_values) / len(hr_values), 1) if hr_values else 0.0,
        "avg_ml_infer_us": round(sum(infer_values) / len(infer_values), 1) if infer_values else 0.0,
        "total_telemetry": total_telemetry,
        "total_alerts": total_alerts,
        "server_time": now_iso(),
    }


# ==============================================================================
# CALLBACK MQTT (KOMPATIBEL PAHO-MQTT v2.1.0)
# ==============================================================================
def on_connect(client: mqtt.Client, userdata: Any, flags: Any, reason_code: Any, properties: Any = None) -> None:
    global mqtt_connected
    if reason_code == 0 or str(reason_code) == "Success":
        mqtt_connected = True
        print(f"[MQTT] Terhubung ke {MQTT_BROKER}:{MQTT_PORT} | Namespace: {MQTT_NAMESPACE}")
        client.subscribe([(TOPIC_TELEMETRY, 0), (TOPIC_ALERT, 1), (TOPIC_STATUS, 1)])
    else:
        mqtt_connected = False
        print(f"[MQTT] Gagal terhubung, kode: {reason_code}")


def on_disconnect(
    client: mqtt.Client, userdata: Any, disconnect_flags: Any, reason_code: Any, properties: Any = None
) -> None:
    global mqtt_connected
    mqtt_connected = False
    print(f"[MQTT] Terputus dari broker (kode: {reason_code}), mencoba menyambung ulang...")


def on_message(client: mqtt.Client, userdata: Any, msg: mqtt.MQTTMessage) -> None:
    topic = msg.topic
    raw_payload = msg.payload.decode("utf-8", errors="replace").strip()
    parts = topic.split("/")
    if len(parts) < 3 or parts[0] != MQTT_NAMESPACE:
        return

    topic_device_id = parts[1]
    msg_type = parts[2]
    timestamp_str = now_iso()

    # 1. Pesan Status Online/Offline (Last Will & Testament)
    if msg_type == "status":
        is_online = True
        try:
            parsed = json.loads(raw_payload)
            status_val = str(parsed.get("status", "ONLINE")).upper()
            is_online = status_val == "ONLINE"
        except json.JSONDecodeError:
            is_online = raw_payload.upper() == "ONLINE"

        with state_lock:
            existing = devices_state.get(
                topic_device_id,
                {
                    "device_id": topic_device_id,
                    "worker_id": "WORKER-001",
                    "safety_status": "SAFE",
                    "zone": "SAFE-A",
                    "zone_name": "Production",
                },
            )
            existing["online"] = is_online
            existing["last_seen"] = timestamp_str
            if is_online:
                existing["_last_seen_epoch"] = time.time()
            devices_state[topic_device_id] = existing
            dev_snapshot = {k: v for k, v in existing.items() if not k.startswith("_")}

        schedule_broadcast(
            {
                "type": "status",
                "device_id": topic_device_id,
                "online": is_online,
                "device": dev_snapshot,
                "metrics": compute_metrics(),
            }
        )
        return

    # Parsing JSON untuk telemetry dan alert
    try:
        data = json.loads(raw_payload)
        if not isinstance(data, dict):
            return
    except json.JSONDecodeError:
        return

    device_id = data.get("device_id") or topic_device_id
    data["device_id"] = device_id
    data["created_at"] = timestamp_str

    # 2. Pesan Telemetri Rutin
    if msg_type == "telemetry":
        insert_telemetry(data, timestamp_str)
        with state_lock:
            updated = {
                **devices_state.get(device_id, {}),
                **data,
                "online": True,
                "last_seen": timestamp_str,
                "_last_seen_epoch": time.time(),
            }
            devices_state[device_id] = updated
            dev_snapshot = {k: v for k, v in updated.items() if not k.startswith("_")}

        schedule_broadcast(
            {
                "type": "telemetry",
                "data": data,
                "device": dev_snapshot,
                "metrics": compute_metrics(),
            }
        )

    # 3. Pesan Peringatan Darurat Instan
    elif msg_type == "alert":
        alert_id = insert_alert(data, timestamp_str)
        data["id"] = alert_id
        with state_lock:
            updated = {
                **devices_state.get(device_id, {}),
                "device_id": device_id,
                "worker_id": data.get("worker_id", devices_state.get(device_id, {}).get("worker_id", "WORKER-001")),
                "safety_status": data.get("safety_status", "DANGER"),
                "emergency_status": "ACTIVE",
                "zone": data.get("zone", devices_state.get(device_id, {}).get("zone", "SAFE-A")),
                "zone_name": data.get("zone_name", devices_state.get(device_id, {}).get("zone_name", "Production")),
                "online": True,
                "last_seen": timestamp_str,
                "_last_seen_epoch": time.time(),
            }
            devices_state[device_id] = updated
            dev_snapshot = {k: v for k, v in updated.items() if not k.startswith("_")}

        schedule_broadcast(
            {
                "type": "alert",
                "data": data,
                "device": dev_snapshot,
                "metrics": compute_metrics(),
            }
        )


def start_mqtt() -> mqtt.Client:
    client_id = f"safework-backend-{uuid.uuid4().hex[:8]}"
    try:
        client = mqtt.Client(
            callback_api_version=mqtt.CallbackAPIVersion.VERSION2,
            client_id=client_id,
        )
    except AttributeError:
        client = mqtt.Client(client_id=client_id)

    client.on_connect = on_connect
    client.on_disconnect = on_disconnect
    client.on_message = on_message
    client.reconnect_delay_set(min_delay=1, max_delay=30)
    client.connect_async(MQTT_BROKER, MQTT_PORT, keepalive=60)
    client.loop_start()
    return client


# ==============================================================================
# LIFESPAN & APLIKASI FASTAPI
# ==============================================================================
@asynccontextmanager
async def lifespan(app: FastAPI):
    global main_event_loop, mqtt_client
    init_db()
    main_event_loop = asyncio.get_running_loop()
    mqtt_client = start_mqtt()
    print("[SERVER] SAFEWORK Control Room Backend siap dijalankan.")
    yield
    if mqtt_client:
        mqtt_client.loop_stop()
        mqtt_client.disconnect()
    print("[SERVER] SAFEWORK Backend dihentikan.")


app = FastAPI(
    title="SAFEWORK K3 Control Room API",
    version="2.0.0",
    lifespan=lifespan,
)

app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_credentials=True,
    allow_methods=["*"],
    allow_headers=["*"],
)

if STATIC_DIR.exists():
    app.mount("/static", StaticFiles(directory=str(STATIC_DIR)), name="static")


# ==============================================================================
# MODEL REQUEST & ENDPOINT REST API
# ==============================================================================
class CommandRequest(BaseModel):
    device_id: Optional[str] = "SAFEWORK-01"
    command: str


@app.get("/")
async def serve_dashboard():
    index_file = STATIC_DIR / "index.html"
    if not index_file.exists():
        return JSONResponse(
            status_code=404,
            content={"detail": "File static/index.html tidak ditemukan."},
        )
    return FileResponse(index_file)


@app.get("/health")
async def health_check():
    return {
        "status": "ok",
        "mqtt_connected": mqtt_connected,
        "namespace": MQTT_NAMESPACE,
        "time": now_iso(),
    }


@app.get("/api/devices")
async def api_get_devices():
    return get_devices_list()


@app.get("/api/telemetry")
async def api_get_telemetry(
    device_id: Optional[str] = Query(default=None),
    limit: int = Query(default=60, ge=1, le=500),
):
    return fetch_recent_telemetry(device_id=device_id, limit=limit)


@app.get("/api/alerts")
async def api_get_alerts(limit: int = Query(default=30, ge=1, le=200)):
    return fetch_recent_alerts(limit=limit)


@app.get("/api/metrics")
async def api_get_metrics():
    return compute_metrics()


@app.post("/api/command")
async def api_send_command(req: CommandRequest):
    if not mqtt_client or not mqtt_connected:
        raise HTTPException(status_code=503, detail="MQTT Broker belum terhubung.")

    cmd = req.command.strip().upper()
    target_device = (req.device_id or "SAFEWORK-01").strip()

    if cmd == "SILENCE_ALL" or target_device.upper() == "ALL":
        targets = [d["device_id"] for d in get_devices_list()] or ["SAFEWORK-01"]
        for dev_id in targets:
            topic = f"{MQTT_NAMESPACE}/{dev_id}/command"
            mqtt_client.publish(topic, "SILENCE", qos=1)
        mqtt_client.publish(f"{MQTT_NAMESPACE}/ALL/command", "SILENCE", qos=1)
        await ws_manager.broadcast(
            {
                "type": "command_ack",
                "device_id": "ALL",
                "command": "SILENCE_ALL",
                "targets": targets,
            }
        )
        return {"status": "sent", "command": "SILENCE_ALL", "targets": targets}

    topic = f"{MQTT_NAMESPACE}/{target_device}/command"
    mqtt_client.publish(topic, cmd, qos=1)

    with state_lock:
        if target_device in devices_state:
            if cmd == "SILENCE":
                devices_state[target_device]["emergency_status"] = "SILENCED"
            elif cmd == "CLEAR":
                devices_state[target_device]["emergency_status"] = "INACTIVE"
                devices_state[target_device]["safety_status"] = "SAFE"
                devices_state[target_device]["fall_status"] = "NORMAL"

    await ws_manager.broadcast(
        {
            "type": "command_ack",
            "device_id": target_device,
            "command": cmd,
            "devices": get_devices_list(),
            "metrics": compute_metrics(),
        }
    )
    return {"status": "sent", "device_id": target_device, "command": cmd}


# ==============================================================================
# ENDPOINT WEBSOCKET REAL-TIME
# ==============================================================================
@app.websocket("/ws")
async def websocket_endpoint(websocket: WebSocket):
    await ws_manager.connect(websocket)
    try:
        # Kirim snapshot data awal begitu browser terhubung
        await websocket.send_text(
            json.dumps(
                {
                    "type": "init",
                    "devices": get_devices_list(),
                    "telemetry": fetch_recent_telemetry(limit=50),
                    "alerts": fetch_recent_alerts(limit=20),
                    "metrics": compute_metrics(),
                }
            )
        )
        while True:
            # Pertahankan koneksi tetap hidup dan tangkap ping dari klien
            await websocket.receive_text()
    except WebSocketDisconnect:
        ws_manager.disconnect(websocket)
    except Exception:
        ws_manager.disconnect(websocket)


# ==============================================================================
# ENTRY POINT SERVER (LOKAL & CLOUD RENDER)
# ==============================================================================
if __name__ == "__main__":
    port = int(os.environ.get("PORT", 8000))
    uvicorn.run("main:app", host="0.0.0.0", port=port)