#!/usr/bin/env python3
"""Sends this computer's state to Nib over USB, once a second."""
import json, os, pathlib, subprocess, time, tomllib
import serial
import agents

PORT = os.environ.get("NIB_PORT", "/dev/serial/by-id/usb-1a86_USB_Serial-if00-port0")
THEME = pathlib.Path.home() / ".local/state/omarchy/current/theme/colors.toml"
KEYS = ("background", "lighter_background", "foreground", "dark_foreground", "accent", "red", "green", "yellow")

def cpu_times():
    v = list(map(int, open("/proc/stat").readline().split()[1:9]))
    return sum(v), v[3] + v[4]

def mem_percent():
    m = {l.split(":")[0]: int(l.split()[1]) for l in open("/proc/meminfo")}
    return round(100 * (1 - m["MemAvailable"] / m["MemTotal"]))

def read(path, default=None):
    try:
        return pathlib.Path(path).read_text().strip()
    except OSError:
        return default

def temperature():
    for d in pathlib.Path("/sys/class/hwmon").glob("hwmon*"):
        if read(d / "name") in ("coretemp", "k10temp"):
            return int(read(d / "temp1_input", 0)) // 1000
    return -1

def battery():
    for d in pathlib.Path("/sys/class/power_supply").glob("BAT*"):
        return int(read(d / "capacity", -1))
    return -1

def bus(*args):
    r = subprocess.run(["busctl", "--user", "--json=short", *args], capture_output=True, text=True, timeout=1)
    return json.loads(r.stdout) if r.returncode == 0 and r.stdout else None

def song():
    try:
        names = bus("call", "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "ListNames")
        for n in names["data"][0]:
            if not n.startswith("org.mpris.MediaPlayer2."):
                continue
            where = (n, "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.Player")
            if bus("get-property", *where, "PlaybackStatus")["data"] != "Playing":
                continue
            m = bus("get-property", *where, "Metadata")["data"]
            title = m.get("xesam:title", {}).get("data", "")
            artist = ", ".join(m.get("xesam:artist", {}).get("data", []))
            return " - ".join(x for x in (title, artist) if x)
    except Exception:
        pass
    return ""

def theme():
    try:
        t = tomllib.loads(THEME.read_text())
        return [int(t[k].lstrip("#"), 16) for k in KEYS]
    except Exception:
        return []

GROWTH = pathlib.Path.home() / ".local/state/nib/growth.json"
HATCH, BUD, BLOOM = 60, 3600, 36000  # seconds of work by that model

class Growth:
    """Each model's creature grows with the time that model has spent working."""
    def __init__(self):
        try:
            self.seconds = json.loads(GROWTH.read_text())
        except (OSError, ValueError):
            self.seconds = {}
        self.saved = self.last = time.time()

    def stage(self, sessions, now):
        step, self.last = min(5, now - self.last), now
        busy = {s["tool"] + "/" + s["model"] for s in sessions if s["state"] in ("thinking", "working", "tidying")}
        for k in busy:
            self.seconds[k] = self.seconds.get(k, 0) + step
        if now - self.saved > 60:
            GROWTH.parent.mkdir(parents=True, exist_ok=True)
            GROWTH.write_text(json.dumps(self.seconds))
            self.saved = now
        for s in sessions:
            t = self.seconds.get(s["tool"] + "/" + s["model"], 0)
            s["stage"] = 0 if t < HATCH else 1 if t < BUD else 2 if t < BLOOM else 3
        return sessions

def plain(text, n):
    return text.encode("ascii", "replace").decode()[:n]

def packed(sessions):
    return [{"i": s["id"][-12:], "t": s["tool"], "m": plain(s["model"], 15), "n": plain(s["name"], 27), "s": s["state"],
             "a": s["age"], "x": s["stage"], "u": s["usage"], "r": s["reset"]} for s in sessions]

def open_port():
    p = serial.Serial()
    p.port, p.baudrate, p.timeout, p.write_timeout = PORT, 460800, 1, 2
    p.dtr = p.rts = False  # leave the board's reset lines alone
    p.exclusive = True
    p.open()
    return p

def main():
    port, last, tick, playing = None, cpu_times(), 0, ""
    growth = Growth()
    while True:
        try:
            if port is None:
                port = open_port()
                print("connected", flush=True)
            total, idle = cpu_times()
            cpu = round(100 * (1 - (idle - last[1]) / max(1, total - last[0])))
            last = (total, idle)
            if tick % 3 == 0:
                playing = song().encode("ascii", "replace").decode()[:60]
            tick += 1
            now = time.time()
            found = agents.sessions(now)
            msg = {"time": int(now) + time.localtime().tm_gmtoff, "cpu": cpu, "mem": mem_percent(),
                   "temp": temperature(), "bat": battery(), "song": playing,
                   "name": read(THEME.parent.parent / "theme.name", ""),
                   "agents": packed(growth.stage(found, now)), "usage": agents.usage(found, now), "theme": theme()}
            port.write((json.dumps(msg, separators=(",", ":")) + "\n").encode())
            port.reset_input_buffer()
        except (serial.SerialException, OSError) as e:
            if port:
                port.close()
                port = None
            print("waiting for Nib:", e, flush=True)
            time.sleep(4)
        time.sleep(1)

if __name__ == "__main__":
    main()
