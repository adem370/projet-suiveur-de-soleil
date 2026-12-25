"""Solar Tracker Dashboard - Flask + pyserial + SQLite.
Usage: python app.py [--port COM3] [--demo]   (sans --port: detection auto)"""
import argparse, csv, io, json, math, random, re, sqlite3, threading, time
import serial, serial.tools.list_ports
from flask import Flask, Response, jsonify, render_template, request

app = Flask(__name__)
DB, lock = "solar.db", threading.Lock()
state = {"connected": False, "ts": 0}
energy = {"pv": 0.0, "load": 0.0}   # Wh
ser = None
CELLS = 2  # 2 elements en serie, 6 V max au total (3 V par element)
SOC = [(2.0, 0), (3.0, 100)]  # tension par element: vide 2,0 V -> plein 3,0 V (lineaire, a adapter a la chimie)

def soc(v):
    if v is None: return None
    if v <= SOC[0][0]: return 0
    for (v0, p0), (v1, p1) in zip(SOC, SOC[1:]):
        if v <= v1: return round(p0 + (v - v0) / (v1 - v0) * (p1 - p0))
    return 100

def db():
    c = sqlite3.connect(DB); c.execute(
        "CREATE TABLE IF NOT EXISTS log2(ts REAL, pv_p REAL, ld_p REAL, bat REAL, t REAL, h REAL, pv_v REAL, pv_i REAL)")
    return c

def alerts(d):
    a = []
    if d.get("bat") and d["bat"] < 2.2 * CELLS: a.append(f"Batterie faible ({d['bat']:.2f} V)")
    if d.get("t") and d["t"] > 45: a.append(f"Temperature elevee ({d['t']:.1f} C)")
    if sum(d["ldr"]) / 4 < 80: a.append("Pas de soleil - mode repos")
    if d["pv_v"] < 1 and sum(d["ldr"]) / 4 > 300: a.append("Soleil present mais tension panneau nulle : verifier cablage")
    return a

def process(raw):
    d = json.loads(raw)
    for k in ("pv_v", "ld_v"): d[k] = max(0, d.get(k) or 0)
    d["ld_p"] = d["ld_v"] * max(0, d["ld_i"]) / 1000
    d["soc"] = soc(d["bat"] / CELLS) if d.get("bat") is not None else None
    d["charging"] = d["pv_v"] > d["bat"] + 0.5
    now = time.time(); dt = now - state["ts"] if state["ts"] and now - state["ts"] < 10 else 0
    energy["load"] += d["ld_p"] * dt / 3600
    d["e_load"] = round(energy["load"], 3)
    d["alerts"] = alerts(d)
    d.update(connected=True, ts=now)
    return d

def logger():
    c = db()
    while True:
        time.sleep(5)
        with lock: d = dict(state)
        if d.get("connected"):
            c.execute("INSERT INTO log2 VALUES(?,?,?,?,?,?,?,?)", (d["ts"], None, d["ld_p"], d["bat"], d["t"], d["h"], d["pv_v"], None))
            c.commit()

def reader(port):
    global ser, state
    while True:
        try:
            p = port or next((x.device for x in serial.tools.list_ports.comports()
                              if any(s in (x.description or "").upper() for s in ("ARDUINO", "CH340", "USB SERIAL"))), None)
            if not p: raise serial.SerialException("Aucun Arduino detecte")
            with serial.Serial(p, 115200, timeout=2) as s:
                ser = s; time.sleep(2); print("Connecte a", p)
                while True:
                    line = s.readline().decode("utf-8", "ignore").strip()
                    if not line: raise serial.SerialException("Timeout")
                    if line.startswith("{"):
                        try: d = process(line)
                        except (ValueError, KeyError, TypeError): continue
                        with lock: state = d
        except (serial.SerialException, OSError) as e:
            print("Serie:", e); ser = None
            with lock: state["connected"] = False
            time.sleep(3)

def demo():
    """Simulateur pour tester le dashboard sans materiel."""
    global state
    pan, tilt, pump, t0 = 90, 60, 0, time.time()
    while True:
        x = time.time() - t0; sun = max(0, math.sin(x / 40))
        raw = {"pv_v": 17 * min(1, sun * 2) if sun > .05 else 0.5,
               "ld_v": 5.0 if pump else 0, "ld_i": 180 if pump else 0, "bat": 5.0 + .8 * sun, "t": 28 + 12 * sun + random.uniform(-.2, .2),
               "h": 55 - 15 * sun, "ldr": [int(700 * sun + random.randint(-40, 40)) for _ in range(4)],
               "pan": int(90 + 50 * math.sin(x / 40 - 1.5)), "tilt": int(60 + 20 * sun), "auto": 1, "pump": pump, "pauto": 1}
        raw["ldr"] = [max(0, v) for v in raw["ldr"]]; pump = int(raw["t"] > 36)
        d = process(json.dumps(raw))
        with lock: state = d
        time.sleep(1)

@app.route("/")
def home(): return render_template("index.html")

@app.route("/api/data")
def api_data():
    with lock: d = dict(state)
    if time.time() - d["ts"] > 5: d["connected"] = False
    return jsonify(d)

@app.route("/api/history")
def history():
    m = request.args.get("minutes", 30, type=int)
    rows = db().execute("SELECT ts,pv_v,ld_p,bat,t,h FROM log2 WHERE ts>? ORDER BY ts", (time.time() - m * 60,)).fetchall()
    return jsonify([dict(zip(("ts", "pv_v", "ld_p", "bat", "t", "h"), r)) for r in rows])

@app.route("/api/command", methods=["POST"])
def command():
    cmd = (request.get_json(silent=True) or {}).get("cmd", "")
    if not re.fullmatch(r"(AUTO|PUMP|PUMPAUTO):[01]|(PAN|TILT):\d{1,3}|TMAX:\d{2}|CAL|CALRESET", cmd): return jsonify(ok=False, error="commande invalide"), 400
    if not ser: return jsonify(ok=False, error="Arduino non connecte"), 503
    ser.write((cmd + "\n").encode()); return jsonify(ok=True)

@app.route("/api/export.csv")
def export():
    out = io.StringIO(); w = csv.writer(out)
    w.writerow(["ts", "pv_p_W", "load_p_W", "bat_V", "temp_C", "hum_%", "pv_V", "pv_mA"])
    w.writerows(db().execute("SELECT * FROM log2 ORDER BY ts").fetchall())
    return Response(out.getvalue(), mimetype="text/csv", headers={"Content-Disposition": "attachment;filename=solar_log.csv"})

if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("--port"); ap.add_argument("--demo", action="store_true")
    a = ap.parse_args(); db().close()
    threading.Thread(target=demo if a.demo else reader, args=(() if a.demo else (a.port,)), daemon=True).start()
    threading.Thread(target=logger, daemon=True).start()
    app.run(host="0.0.0.0", port=5000, debug=False)
