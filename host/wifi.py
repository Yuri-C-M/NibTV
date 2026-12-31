#!/usr/bin/env python3
"""Sets up Wi-Fi on the board over the USB cable.

    wifi.py setup     ask for the network, send it to the board, save the shared key
    wifi.py setup --this-network
                      the same, using the network this computer is on (NetworkManager)
    wifi.py status    what the board says about its connection
    wifi.py test      send one update over Wi-Fi
    wifi.py off       make the board and this computer forget it all
"""
import getpass, json, os, secrets, subprocess, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import link

def ask(port, line, wait=3):
    return link.ask(port, line, "WIFI ", wait).removeprefix("WIFI ")

def fields(answer):
    return dict(part.split("=", 1) for part in answer.split() if "=" in part)

def nmcli(*args):
    r = subprocess.run(["nmcli", *args], capture_output=True, text=True, timeout=30)
    return r.stdout.rstrip("\n") if r.returncode == 0 else ""

def this_network():
    """Name and password of the Wi-Fi this computer is on. The password is never printed."""
    try:
        active = next((l for l in nmcli("-t", "-f", "TYPE,UUID", "connection", "show", "--active").splitlines()
                       if l.startswith("802-11-wireless:")), "")
        uuid = active.partition(":")[2]
        get = lambda field: nmcli("-s", "-g", field, "connection", "show", uuid) if uuid else ""
        ssid, password = get("802-11-wireless.ssid"), get("802-11-wireless-security.psk")
    except (OSError, subprocess.TimeoutExpired):
        ssid = password = ""
    if not ssid or not password:
        sys.exit("could not read this network from NetworkManager; run: wifi.py setup")
    print(f"Using {ssid}, the network this computer is on.")
    return ssid, password

def setup(port, network=None):
    if network:
        ssid, password = network
    else:
        ssid = input("Network name (2.4 GHz only): ").strip()
        password = getpass.getpass("Password: ")
    if not ssid:
        sys.exit("no network name given")
    key = secrets.token_hex(32)
    if not ask(port, "wifi " + json.dumps({"ssid": ssid, "pass": password, "key": key}), wait=5):
        sys.exit("the board did not answer; is it running this version of the firmware?")
    print("Saved on the board. Connecting", end="", flush=True)
    for _ in range(30):
        time.sleep(1)
        state = fields(ask(port, "wifi status"))
        if state.get("ip", "0.0.0.0") != "0.0.0.0":
            break
        print(".", end="", flush=True)
    else:
        sys.exit("\nThe board could not join. Check the name and password, then run setup again.")
    link.CONFIG.parent.mkdir(parents=True, exist_ok=True)
    with open(os.open(link.CONFIG, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600), "w") as f:
        json.dump({"key": key, "name": state["name"], "ip": state["ip"]}, f)
    print(f"\nConnected as {state['name']}.local ({state['ip']}). Unplug the data cable and power it from any USB charger.")

def main(command, *options):
    if command == "test":
        w = link.Wifi()
        w.send(json.dumps({"time": int(time.time()) + time.localtime().tm_gmtoff}))
        print("the board accepted an update over Wi-Fi")
        return
    if command not in ("setup", "status", "off"):
        sys.exit(__doc__)
    network = this_network() if "--this-network" in options else None  # before touching the board
    running = subprocess.run(["systemctl", "--user", "is-active", "-q", "nib"]).returncode == 0
    if running:
        subprocess.run(["systemctl", "--user", "stop", "nib"])
    try:
        port = link.open_serial()
        link.check_is_nib(port)  # before a password goes anywhere
        if command == "setup":
            setup(port, network)
        elif command == "status":
            print(ask(port, "wifi status") or "no answer")
        else:
            print(ask(port, "wifi off") or "no answer")
            link.CONFIG.unlink(missing_ok=True)
    except OSError as e:
        sys.exit(str(e))
    finally:
        if running:
            subprocess.run(["systemctl", "--user", "start", "nib"])

if __name__ == "__main__":
    main(*(sys.argv[1:] or [""]))
