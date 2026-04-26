"""
Flask bridge for Smart Parking System
Keeps the C binary running as a persistent subprocess.
Sends JSON commands to its stdin, reads JSON responses from stdout.

Run:
    pip install flask
    python app.py

Then open http://localhost:5000 in your browser.
"""

import subprocess, threading, json, os, sys
from flask import Flask, request, jsonify, send_from_directory

app = Flask(__name__, static_folder="static")

# ── locate the compiled C binary ─────────────────────────────────────────
BASE_DIR   = os.path.dirname(os.path.abspath(__file__))
BINARY     = os.path.join(BASE_DIR, "parking_server")

if not os.path.exists(BINARY):
    sys.exit(f"[ERROR] Binary not found: {BINARY}\n"
             f"Compile first:  gcc -o parking_server parking_server.c")

# ── spawn C process once, keep it alive ──────────────────────────────────
proc = subprocess.Popen(
    [BINARY],
    stdin=subprocess.PIPE,
    stdout=subprocess.PIPE,
    stderr=subprocess.DEVNULL,
    text=True,
    bufsize=1,          # line-buffered
)

# Discard the startup "ready" line
proc.stdout.readline()

# Mutex so concurrent HTTP requests don't interleave writes
lock = threading.Lock()

def send_command(obj: dict) -> dict:
    """Send one JSON command to the C process and return its JSON response."""
    line = json.dumps(obj, separators=(',', ':')) + "\n"
    with lock:
        proc.stdin.write(line)
        proc.stdin.flush()
        response_line = proc.stdout.readline()
    return json.loads(response_line)

# ── routes ────────────────────────────────────────────────────────────────

@app.route("/")
def index():
    return send_from_directory(BASE_DIR, "index.html")

@app.route("/api/status")
def api_status():
    return jsonify(send_command({"cmd": "status"}))

@app.route("/api/park", methods=["POST"])
def api_park():
    data   = request.get_json(force=True)
    car_id = data.get("car_id", "").strip().upper()
    if not car_id:
        return jsonify({"ok": False, "msg": "car_id is required"}), 400
    return jsonify(send_command({"cmd": "park", "car_id": car_id}))

@app.route("/api/remove", methods=["POST"])
def api_remove():
    data   = request.get_json(force=True)
    car_id = data.get("car_id", "").strip().upper()
    if not car_id:
        return jsonify({"ok": False, "msg": "car_id is required"}), 400
    return jsonify(send_command({"cmd": "remove", "car_id": car_id}))

# ── main ──────────────────────────────────────────────────────────────────
if __name__ == "__main__":
    print("=" * 52)
    print("  Smart Parking System — Flask bridge")
    print("  C backend PID:", proc.pid)
    print("  Open: http://localhost:5000")
    print("=" * 52)
    app.run(debug=False, port=5000)