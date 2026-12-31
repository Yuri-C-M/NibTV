#!/usr/bin/env python3
"""Shows made-up sessions on the board for two minutes, one state after another.
Stops the nib service while it runs and starts it again afterwards."""
import json, pathlib, subprocess, sys, time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "host"))
import nibd

CAST = [("claude", "Sonnet 5.6"), ("claude", "Opus 5.6"), ("codex", "GPT 6.3-astra"), ("copilot", "Copilot"),
        ("gemini", "Gemini"), ("pi", "pi")]
SCENES = [("thinking", "working", "working", "thinking", "working", "thinking"),
          ("reply", "working", "done", "thinking", "idle", "working"),
          ("done", "stalled", "limit", "error", "tidying", "done"),
          ("idle",) * 6]

def message(states, age):
    agents = [{"i": f"demo{i}", "t": t, "m": m, "n": f"Demo {t} {i + 1}", "s": s, "a": age, "x": 2,
               "u": 100 if s == "limit" else -1, "r": 95 if s == "limit" else 0}
              for i, ((t, m), s) in enumerate(zip(CAST, states))]
    rank = ["reply", "limit", "error", "stalled", "working", "thinking", "tidying", "done", "idle"]
    now = time.time()
    return {"time": int(now) + time.localtime().tm_gmtoff, "cpu": 30, "mem": nibd.mem_percent(), "temp": nibd.temperature(),
            "bat": nibd.battery(), "song": "", "name": "retro-82", "theme": nibd.theme(),
            "usage": [{"t": "claude", "a": 28, "ar": 140, "b": 55, "br": 5000, "c": -1},
                      {"t": "codex", "a": 92, "ar": 95, "b": 49, "br": 8000, "c": -1},
                      {"t": "copilot", "a": -1, "ar": 0, "b": -1, "br": 0, "c": 42},
                      {"t": "gemini", "a": -1, "ar": 0, "b": -1, "br": 0, "c": -1},
                      {"t": "pi", "a": -1, "ar": 0, "b": -1, "br": 0, "c": -1}],
            "agents": sorted(agents, key=lambda a: rank.index(a["s"]))}

subprocess.run(["systemctl", "--user", "stop", "nib"])
try:
    port = nibd.open_port()
    time.sleep(2)
    for states in SCENES:
        print(", ".join(states), flush=True)
        for age in range(30):
            port.write((json.dumps(message(states, age), separators=(",", ":")) + "\n").encode())
            time.sleep(1)
finally:
    subprocess.run(["systemctl", "--user", "start", "nib"])
