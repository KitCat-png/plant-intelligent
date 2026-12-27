"""
Plant Intelligent — Flask Telemetry Backend & SQLite Storage Server.

Receives HTTP POST JSON payloads from the ATmega328P + ESP-01S hardware unit,
persists time-series sensor readings and deduplicated alerts in SQLite (`plant.db`),
and serves both the retro Tamagotchi web dashboard and its JSON REST API.
"""

import sqlite3
from datetime import datetime, timedelta
from pathlib import Path
from flask import Flask, jsonify, render_template, request

app = Flask(__name__)

# Store the SQLite database alongside this script regardless of working directory
DB_PATH = Path(__file__).parent / "plant.db"

# Cooldown window (4 hours) between consecutive alerts of the same mood to prevent log spam
ALERT_COOLDOWN_MINUTES = 240

# Message templates for abnormal moods (FELIZ and NOITE intentionally do not trigger alerts)
ALERT_MESSAGES = {
    "SEDE": "Tenho sede! Rega-me por favor (solo a {soil_pct}%).",
    "ENCHARCADO": "Glub glub... agua a mais! Solo encharcado a {soil_pct}%.",
    "CALOR": "Esta demasiado calor aqui! ({temp} C)",
    "FRIO": "Brrr, estou com frio! ({temp} C)",
}


def get_db():
    """Open a SQLite connection configured with sqlite3.Row for dict-like column access."""
    conn = sqlite3.connect(DB_PATH)
    conn.row_factory = sqlite3.Row
    return conn


def init_db():
    """Create the `readings` and `alerts` tables on startup if they do not already exist."""
    with get_db() as conn:
        # Time-series telemetry table storing each ESP-01S HTTP POST packet
        conn.execute("""
            CREATE TABLE IF NOT EXISTS readings (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                created_at TEXT NOT NULL,
                rtc_time TEXT,
                temp REAL NOT NULL,
                air_hum INTEGER NOT NULL,
                pressure INTEGER NOT NULL,
                lux INTEGER NOT NULL,
                soil_pct INTEGER NOT NULL,
                soil_raw INTEGER NOT NULL,
                mood TEXT NOT NULL
            )
        """)
        # Deduplicated alert history table shown in the dashboard's alert diary
        conn.execute("""
            CREATE TABLE IF NOT EXISTS alerts (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                created_at TEXT NOT NULL,
                mood TEXT NOT NULL,
                message TEXT NOT NULL
            )
        """)


def maybe_log_alert(conn, mood, data):
    """
    Record an alert in the `alerts` table if `mood` is an alertable stress state
    and no identical alert has been logged within ALERT_COOLDOWN_MINUTES.

    Returns True if a new alert was inserted, False otherwise.
    """
    if mood not in ALERT_MESSAGES:
        return False

    # Check the timestamp of the most recent alert for this exact mood
    row = conn.execute(
        "SELECT created_at FROM alerts WHERE mood = ? ORDER BY id DESC LIMIT 1",
        (mood,),
    ).fetchone()

    now = datetime.now()
    if row:
        last_sent = datetime.fromisoformat(row["created_at"])
        if now - last_sent < timedelta(minutes=ALERT_COOLDOWN_MINUTES):
            return False

    message = ALERT_MESSAGES[mood].format(**data)
    conn.execute(
        "INSERT INTO alerts (created_at, mood, message) VALUES (?, ?, ?)",
        (now.isoformat(timespec="seconds"), mood, message),
    )
    print(f"[ALERTA] ({mood}): {message}")
    return True


@app.route("/")
def index():
    """Serve the main retro Tamagotchi web dashboard HTML page."""
    return render_template("index.html")


@app.route("/api/readings", methods=["POST"])
def add_reading():
    """
    Telemetry ingestion endpoint called periodically by the ESP-01S (esp01_send_reading).

    Validates all required sensor fields, stores the reading with the server's ISO-8601
    timestamp (plus the board's DS3231 RTC string), evaluates alert logging, and returns HTTP 201.
    """
    data = request.get_json(silent=True) or {}
    required = ("temp", "air_hum", "pressure", "lux", "soil_pct", "soil_raw", "mood")
    if not all(k in data for k in required):
        return jsonify({"error": "Campos em falta"}), 400

    now_iso = datetime.now().isoformat(timespec="seconds")
    mood = str(data["mood"]).upper()

    with get_db() as conn:
        # Parameterized query prevents SQL injection and enforces explicit numeric types
        conn.execute(
            """
            INSERT INTO readings
                (created_at, rtc_time, temp, air_hum, pressure, lux, soil_pct, soil_raw, mood)
            VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)
            """,
            (
                now_iso,
                data.get("rtc", ""),
                float(data["temp"]),
                int(data["air_hum"]),
                int(data["pressure"]),
                int(data["lux"]),
                int(data["soil_pct"]),
                int(data["soil_raw"]),
                mood,
            ),
        )
        alert_logged = maybe_log_alert(conn, mood, data)

    print(
        f"[OK] {now_iso} | T={data['temp']}C H={data['air_hum']}% "
        f"P={data['pressure']}hPa L={data['lux']}lx Solo={data['soil_pct']}% ({mood})"
    )
    return jsonify({"status": "ok", "alert_logged": alert_logged}), 201


@app.route("/api/readings/latest", methods=["GET"])
def latest_reading():
    """Return the single most recent telemetry record as JSON, or {} if the DB is empty."""
    with get_db() as conn:
        row = conn.execute("SELECT * FROM readings ORDER BY id DESC LIMIT 1").fetchone()
    return jsonify(dict(row) if row else {})


@app.route("/api/readings/history", methods=["GET"])
def history():
    """
    Return readings from the past `hours` hours (default 24) in chronological order
    for plotting on the dashboard's historical chart.
    """
    hours = request.args.get("hours", default=24, type=int)
    since = (datetime.now() - timedelta(hours=hours)).isoformat(timespec="seconds")
    with get_db() as conn:
        rows = conn.execute(
            "SELECT * FROM readings WHERE created_at >= ? ORDER BY id ASC",
            (since,),
        ).fetchall()
    return jsonify([dict(r) for r in rows])


@app.route("/api/alerts", methods=["GET"])
def list_alerts():
    """Return the 20 most recent alert records (newest first) for the dashboard alert diary."""
    with get_db() as conn:
        rows = conn.execute("SELECT * FROM alerts ORDER BY id DESC LIMIT 20").fetchall()
    return jsonify([dict(r) for r in rows])


if __name__ == "__main__":
    init_db()
    # Bind to 0.0.0.0 so the ESP-01S on the local Wi-Fi network can reach port 5001
    app.run(host="0.0.0.0", port=5001, debug=False)