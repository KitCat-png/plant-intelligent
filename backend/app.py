import sqlite3
import urllib.request
from datetime import datetime, timedelta
from pathlib import Path
from flask import Flask, jsonify, request
from flask import Flask, jsonify, render_template, request

app = Flask(__name__)

DB_PATH = Path(__file__).parent / "plant.db"

# Muda para um nome único teu (usa o mesmo nome na app ntfy)
NTFY_TOPIC = "plant-intelligent1234"
ALERT_COOLDOWN_MINUTES = 240  # 4 horas entre alertas iguais (evita spam)

ALERT_MESSAGES = {
    "SEDE": ("Tenho sede! Rega-me por favor (solo a {soil_pct}%).", "droplet"),
    "ENCHARCADO": ("Glub glub... agua a mais! Solo encharcado a {soil_pct}%.", "ocean"),
    "CALOR": ("Esta demasiado calor aqui! ({temp} C)", "thermometer"),
    "FRIO": ("Brrr, estou com frio! ({temp} C)", "snowflake"),
}


def get_db():
    conn = sqlite3.connect(DB_PATH)
    conn.row_factory = sqlite3.Row
    return conn


def init_db():
    with get_db() as conn:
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
        conn.execute("""
            CREATE TABLE IF NOT EXISTS alerts (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                created_at TEXT NOT NULL,
                mood TEXT NOT NULL,
                message TEXT NOT NULL
            )
        """)


def maybe_send_alert(conn, mood, data):
    if mood not in ALERT_MESSAGES:
        return False

    row = conn.execute(
        "SELECT created_at FROM alerts WHERE mood = ? ORDER BY id DESC LIMIT 1",
        (mood,),
    ).fetchone()

    now = datetime.now()
    if row:
        last_sent = datetime.fromisoformat(row["created_at"])
        if now - last_sent < timedelta(minutes=ALERT_COOLDOWN_MINUTES):
            return False

    template, tag = ALERT_MESSAGES[mood]
    message = template.format(**data)

    try:
        req = urllib.request.Request(
            f"https://ntfy.sh/{NTFY_TOPIC}",
            data=message.encode("utf-8"),
            headers={
                "Title": "Plant Intelligent",
                "Tags": tag,
            },
            method="POST",
        )
        urllib.request.urlopen(req, timeout=5)
    except Exception as e:
        print(f"[ntfy] Erro ao enviar notificacao: {e}")
        return False

    conn.execute(
        "INSERT INTO alerts (created_at, mood, message) VALUES (?, ?, ?)",
        (now.isoformat(timespec="seconds"), mood, message),
    )
    print(f"[ntfy] Alerta enviado ({mood}): {message}")
    return True


@app.route("/api/readings", methods=["POST"])
def add_reading():
    data = request.get_json(silent=True) or {}
    required = ("temp", "air_hum", "pressure", "lux", "soil_pct", "soil_raw", "mood")
    if not all(k in data for k in required):
        return jsonify({"error": "Campos em falta"}), 400

    now_iso = datetime.now().isoformat(timespec="seconds")
    mood = str(data["mood"]).upper()

    with get_db() as conn:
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
        alert_sent = maybe_send_alert(conn, mood, data)

    print(
        f"[OK] {now_iso} | T={data['temp']}C H={data['air_hum']}% "
        f"P={data['pressure']}hPa L={data['lux']}lx Solo={data['soil_pct']}% ({mood})"
    )
    return jsonify({"status": "ok", "alert_sent": alert_sent}), 201


@app.route("/api/readings/latest", methods=["GET"])
def latest_reading():
    with get_db() as conn:
        row = conn.execute("SELECT * FROM readings ORDER BY id DESC LIMIT 1").fetchone()
    return jsonify(dict(row) if row else {})


@app.route("/api/readings/history", methods=["GET"])
def history():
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
    with get_db() as conn:
        rows = conn.execute("SELECT * FROM alerts ORDER BY id DESC LIMIT 20").fetchall()
    return jsonify([dict(r) for r in rows])

@app.route("/")
def index():
    return render_template("index.html")

if __name__ == "__main__":
    init_db()
    app.run(host="0.0.0.0", port=5001, debug=False)