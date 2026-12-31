#!/usr/bin/env python3
"""Says why nothing is showing up: checks the computer, the board and the link between them."""
import grp, json, os, pathlib, re, shlex, subprocess, sys, time

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "host"))
import agents
import link

HOME = pathlib.Path.home()
problems = 0

def say(ok, text, fix=""):
    global problems
    mark = {True: "ok  ", False: "FAIL", None: "note"}[ok]
    problems += ok is False
    print(f"  {mark}  {text}" + (f"\n        -> {fix}" if fix and ok is not True else ""))

def wanted_version():
    return re.search(r'NIB_VERSION "([^"]+)"', (ROOT / "src/version.h").read_text())[1]

def hook_problem(settings):
    """None when Claude Code will run this copy's hooks, otherwise what is wrong."""
    commands = [h.get("command", "") for groups in settings.get("hooks", {}).values()
                for g in groups for h in g.get("hooks", [])]
    ours = [c for c in commands if "nib_hook.py" in c]
    if not ours:
        return "the Claude Code hooks are not installed"
    if not any(str(ROOT / "host/nib_hook.py") in shlex.split(c) for c in ours):
        return "the hooks point at another copy of the project"
    return None

def service(command):
    return subprocess.run(["systemctl", "--user", command, "-q", "nib"], capture_output=True).returncode == 0

def check_computer():
    print("Computer")
    say(sys.version_info >= (3, 11), f"Python {sys.version_info.major}.{sys.version_info.minor}", "3.11 or newer is needed")
    for module in ("serial", "cryptography"):
        try:
            __import__(module)
        except ImportError:
            say(False, f"the {module} package is missing", "run ./setup.sh")
    say(service("is-enabled") or None, "bridge starts at login", "run ./setup.sh install")
    say(service("is-active"), "bridge is running", "systemctl --user start nib; journalctl --user -u nib")
    path = HOME / ".claude/settings.json"
    if path.exists():
        try:
            settings = json.loads(path.read_text())
        except ValueError:
            say(False, f"{path} is not valid JSON")
        else:
            why = hook_problem(settings)
            say(why is None, why or "Claude Code hooks installed", "run ./setup.sh install")
            say("nib_status.py" in settings.get("statusLine", {}).get("command", "") or None,
                "Claude usage status line", "another status line is in use, so Claude usage will not show")
    found = agents.sessions()
    say(True if found else None, f"{len(found)} open session(s) found", "start Claude Code, Codex, Copilot, pi or Antigravity")

def check_board():
    print("Board")
    if not os.path.exists(link.PORT):
        if link.CONFIG.exists():
            try:
                w = link.Wifi()
                w.send(json.dumps({"time": int(time.time()) + time.localtime().tm_gmtoff}))
                w.close()
                say(True, "answers over Wi-Fi")
            except (OSError, ValueError, KeyError) as e:
                say(False, f"not on USB, and Wi-Fi failed: {e}", "check it has power and is on the same network")
        else:
            say(False, f"no board at {link.PORT}", "use a data cable, or set NIB_PORT to its port")
        return
    device = os.path.realpath(link.PORT)
    if not os.access(device, os.R_OK | os.W_OK):
        group = grp.getgrgid(os.stat(device).st_gid).gr_name
        say(False, f"no permission to open {device}", f"sudo usermod -aG {group} $USER, then log in again")
        return
    running = service("is-active")
    if running:
        subprocess.run(["systemctl", "--user", "stop", "nib"])
    answer = ""
    try:
        port = link.open_serial()
        time.sleep(4)  # opening the port restarts the board
        port.reset_input_buffer()
        port.write(b"info\n")
        end = time.time() + 3
        while time.time() < end and not answer.startswith("screen="):
            answer = port.readline().decode(errors="replace").strip()
        port.close()
    except OSError as e:
        say(False, f"could not use the port: {e}", "close other programs that have it open")
    finally:
        if running:
            subprocess.run(["systemctl", "--user", "start", "nib"])
    if answer.startswith("screen="):
        version = dict(p.split("=", 1) for p in answer.split()).get("version", "older than 1.0.0")
        say(version == wanted_version(), f"firmware {version}", f"this copy has {wanted_version()}: run ./setup.sh flash")
    else:
        say(False, "the board does not answer", "is Nib flashed? run ./setup.sh flash")
    say(True if link.CONFIG.exists() else None, "Wi-Fi mode", "not set up (optional): host/wifi.py setup")

if __name__ == "__main__":
    check_computer()
    check_board()
    print("All good." if not problems else f"{problems} thing(s) to fix.")
    sys.exit(bool(problems))
