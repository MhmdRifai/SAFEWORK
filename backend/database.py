import sqlite3
import threading
from datetime import datetime, timezone
from pathlib import Path
from typing import Any, Dict, List, Optional

DB_PATH = Path(__file__).resolve().parent / "safework.db"
_db_lock = threading.Lock()


def _get_connection() -> sqlite3.Connection:
    conn = sqlite3.connect(DB_PATH, check_same_thread=False)
    conn.row_factory = sqlite3.Row
    return conn


def init_db() -> None:
    with _db_lock:
        conn = _get_connection()
        try:
            cur = conn.cursor()
            cur.execute(
                """
                CREATE TABLE IF NOT EXISTS telemetry_logs (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    received_at TEXT NOT NULL,
                    device_id TEXT NOT NULL,
                    worker_id TEXT NOT NULL,
                    data_source TEXT NOT NULL,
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
                    model_type TEXT DEFAULT 'EDGE_RF',
                    ml_infer_us INTEGER DEFAULT 0,
                    emergency_status TEXT,
                    safety_status TEXT,
                    device_timestamp_ms INTEGER
                )
                """
            )
            for alter_sql in [
                "ALTER TABLE telemetry_logs ADD COLUMN model_type TEXT DEFAULT 'EDGE_RF'",
                "ALTER TABLE telemetry_logs ADD COLUMN ml_infer_us INTEGER DEFAULT 0",
            ]:
                try:
                    cur.execute(alter_sql)
                except sqlite3.OperationalError:
                    pass

            cur.execute(
                """
                CREATE TABLE IF NOT EXISTS alert_logs (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    received_at TEXT NOT NULL,
                    device_id TEXT NOT NULL,
                    worker_id TEXT NOT NULL,
                    data_source TEXT NOT NULL,
                    event_type TEXT NOT NULL,
                    reason TEXT,
                    emergency_status TEXT,
                    zone TEXT,
                    heart_rate REAL,
                    acc_mag REAL,
                    device_timestamp_ms INTEGER
                )
                """
            )

            # Indeks untuk mempercepat query multi-worker per device_id
            cur.execute(
                "CREATE INDEX IF NOT EXISTS idx_telemetry_device_id ON telemetry_logs(device_id, id DESC)"
            )
            cur.execute(
                "CREATE INDEX IF NOT EXISTS idx_alerts_device_id ON alert_logs(device_id, id DESC)"
            )
            conn.commit()
        finally:
            conn.close()


def insert_telemetry(payload: Dict[str, Any]) -> Dict[str, Any]:
    received_at = datetime.now(timezone.utc).astimezone().strftime("%Y-%m-%d %H:%M:%S")
    record = {
        "received_at": received_at,
        "device_id": payload.get("device_id", "SAFEWORK-01"),
        "worker_id": payload.get("worker_id", "WORKER-001"),
        "data_source": payload.get("data_source", "SIMULATED"),
        "heart_rate": float(payload.get("heart_rate", 0.0)),
        "acc_mag": float(payload.get("acc_mag", 0.0)),
        "gyro_mag": float(payload.get("gyro_mag", 0.0)),
        "zone": payload.get("zone", "UNKNOWN"),
        "zone_name": payload.get("zone_name", "Unknown"),
        "rssi": int(payload.get("rssi", -100)),
        "beacon_visible": 1 if payload.get("beacon_visible", True) else 0,
        "fall_status": payload.get("fall_status", "NORMAL"),
        "fatigue_status": payload.get("fatigue_status", "LOW"),
        "fatigue_score": float(payload.get("fatigue_score", 0.0)),
        "model_type": payload.get("model_type", "EDGE_RF"),
        "ml_infer_us": int(payload.get("ml_infer_us", 0)),
        "emergency_status": payload.get("emergency_status", "INACTIVE"),
        "safety_status": payload.get("safety_status", "SAFE"),
        "device_timestamp_ms": int(payload.get("timestamp_ms", 0)),
    }

    with _db_lock:
        conn = _get_connection()
        try:
            cur = conn.cursor()
            cur.execute(
                """
                INSERT INTO telemetry_logs (
                    received_at, device_id, worker_id, data_source,
                    heart_rate, acc_mag, gyro_mag, zone, zone_name, rssi,
                    beacon_visible, fall_status, fatigue_status, fatigue_score,
                    model_type, ml_infer_us,
                    emergency_status, safety_status, device_timestamp_ms
                ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
                """,
                (
                    record["received_at"],
                    record["device_id"],
                    record["worker_id"],
                    record["data_source"],
                    record["heart_rate"],
                    record["acc_mag"],
                    record["gyro_mag"],
                    record["zone"],
                    record["zone_name"],
                    record["rssi"],
                    record["beacon_visible"],
                    record["fall_status"],
                    record["fatigue_status"],
                    record["fatigue_score"],
                    record["model_type"],
                    record["ml_infer_us"],
                    record["emergency_status"],
                    record["safety_status"],
                    record["device_timestamp_ms"],
                ),
            )
            record["id"] = cur.lastrowid
            conn.commit()
        finally:
            conn.close()

    record["beacon_visible"] = bool(record["beacon_visible"])
    return record


def insert_alert(payload: Dict[str, Any]) -> Dict[str, Any]:
    received_at = datetime.now(timezone.utc).astimezone().strftime("%Y-%m-%d %H:%M:%S")
    record = {
        "received_at": received_at,
        "device_id": payload.get("device_id", "SAFEWORK-01"),
        "worker_id": payload.get("worker_id", "WORKER-001"),
        "data_source": payload.get("data_source", "SIMULATED"),
        "event_type": payload.get("event_type", "UNKNOWN_EVENT"),
        "reason": payload.get("reason", payload.get("fatigue_status", "NONE")),
        "emergency_status": payload.get("emergency_status", "WARNING"),
        "zone": payload.get("zone", "UNKNOWN"),
        "heart_rate": float(payload.get("heart_rate", 0.0)),
        "acc_mag": float(payload.get("acc_mag", 0.0)),
        "device_timestamp_ms": int(payload.get("timestamp_ms", 0)),
    }

    with _db_lock:
        conn = _get_connection()
        try:
            cur = conn.cursor()
            cur.execute(
                """
                INSERT INTO alert_logs (
                    received_at, device_id, worker_id, data_source,
                    event_type, reason, emergency_status, zone,
                    heart_rate, acc_mag, device_timestamp_ms
                ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
                """,
                (
                    record["received_at"],
                    record["device_id"],
                    record["worker_id"],
                    record["data_source"],
                    record["event_type"],
                    record["reason"],
                    record["emergency_status"],
                    record["zone"],
                    record["heart_rate"],
                    record["acc_mag"],
                    record["device_timestamp_ms"],
                ),
            )
            record["id"] = cur.lastrowid
            conn.commit()
        finally:
            conn.close()

    return record


def get_recent_telemetry(limit: int = 30, device_id: Optional[str] = None) -> List[Dict[str, Any]]:
    with _db_lock:
        conn = _get_connection()
        try:
            cur = conn.cursor()
            if device_id:
                cur.execute(
                    "SELECT * FROM telemetry_logs WHERE device_id = ? ORDER BY id DESC LIMIT ?",
                    (device_id, limit),
                )
            else:
                cur.execute(
                    "SELECT * FROM telemetry_logs ORDER BY id DESC LIMIT ?",
                    (limit,),
                )
            rows = [dict(r) for r in cur.fetchall()]
            for r in rows:
                r["beacon_visible"] = bool(r["beacon_visible"])
            return rows
        finally:
            conn.close()


def get_recent_alerts(limit: int = 25, device_id: Optional[str] = None) -> List[Dict[str, Any]]:
    with _db_lock:
        conn = _get_connection()
        try:
            cur = conn.cursor()
            if device_id:
                cur.execute(
                    "SELECT * FROM alert_logs WHERE device_id = ? ORDER BY id DESC LIMIT ?",
                    (device_id, limit),
                )
            else:
                cur.execute(
                    "SELECT * FROM alert_logs ORDER BY id DESC LIMIT ?",
                    (limit,),
                )
            return [dict(r) for r in cur.fetchall()]
        finally:
            conn.close()


def get_latest_per_device() -> List[Dict[str, Any]]:
    with _db_lock:
        conn = _get_connection()
        try:
            cur = conn.cursor()
            cur.execute(
                """
                SELECT t.*
                FROM telemetry_logs t
                INNER JOIN (
                    SELECT device_id, MAX(id) AS max_id
                    FROM telemetry_logs
                    GROUP BY device_id
                ) latest ON t.id = latest.max_id
                ORDER BY t.device_id ASC
                """
            )
            rows = [dict(r) for r in cur.fetchall()]
            for r in rows:
                r["beacon_visible"] = bool(r["beacon_visible"])
            return rows
        finally:
            conn.close()