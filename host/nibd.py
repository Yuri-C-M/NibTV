#!/usr/bin/env python3
"""Sends this computer's state to Nib once a second, by cable or Wi-Fi."""
import json, os, pathlib, subprocess, time, tomllib
import agents
import link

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
            saved = json.loads(GROWTH.read_text())
        except (OSError, ValueError):
            saved = {}
        self.seconds = {k: v for k, v in agents.obj(saved).items() if agents.num(v, None) is not None}
        self.saved = self.last = time.time()

    def stage(self, sessions, now):
        step, self.last = min(5, now - self.last), now
        busy = {s["tool"] + "/" + s["model"] for s in sessions if s["state"] in ("thinking", "working", "tidying")}
        for k in busy:
            self.seconds[k] = self.seconds.get(k, 0) + step
        if now - self.saved > 60:
            GROWTH.parent.mkdir(parents=True, exist_ok=True)
            tmp = GROWTH.with_suffix(".tmp")
            tmp.write_text(json.dumps(self.seconds))
            tmp.replace(GROWTH)
            self.saved = now
        for s in sessions:
            t = self.seconds.get(s["tool"] + "/" + s["model"], 0)
            s["stage"] = 0 if t < HATCH else 1 if t < BUD else 2 if t < BLOOM else 3
        return sessions

def plain(text, n):
    """What the board's font can show. Control characters would also swell the message."""
    return "".join(c if " " <= c <= "~" else "?" for c in str(text)[:n])

def packed(sessions):
    return [{"i": s["id"][-12:], "t": s["tool"], "m": plain(s["model"], 15), "n": plain(s["name"], 27), "s": s["state"],
             "a": s["age"], "x": s["stage"], "u": s["usage"], "r": s["reset"]} for s in sessions]

def main():
    board, last, tick, playing, refused, said = None, cpu_times(), 0, "", None, ""
    growth = Growth()
    while True:
        try:
            # plugging the cable in takes over from Wi-Fi
            if board and board.name == "Wi-Fi" and link.plugged() not in (None, refused):
                try:
                    usb = link.cable()
                    board.close()
                    board = usb
                    print("connected over USB", flush=True)
                except OSError as e:
                    refused = link.plugged()  # not usable: stay on Wi-Fi until that changes
                    print(e, flush=True)
            if board is None:
                board = link.connect()
                print("connected over", board.name, flush=True)
                said = ""
            total, idle = cpu_times()
            cpu = round(100 * (1 - (idle - last[1]) / max(1, total - last[0])))
            last = (total, idle)
            if tick % 3 == 0:
                playing = plain(song(), 60)
            tick += 1
            now = time.time()
            found = agents.sessions(now)
            msg = {"time": int(now) + time.localtime().tm_gmtoff, "cpu": cpu, "mem": mem_percent(),
                   "temp": temperature(), "bat": battery(), "song": playing,
                   "name": read(THEME.parent.parent / "theme.name", ""),
                   "agents": packed(growth.stage(found, now)), "usage": agents.usage(found, now), "theme": theme()}
            board.send(json.dumps(msg, separators=(",", ":")))
        except Exception as e:  # serial errors are OSErrors; anything else must not end the bridge either
            if board:
                board.close()
                board = None
            why = f"waiting for Nib: {type(e).__name__}: {e}"
            if why != said:  # once, not every few seconds for as long as it lasts
                print(why, flush=True)
                said = why
            time.sleep(4)
        time.sleep(1)

if __name__ == "__main__":
    main()
