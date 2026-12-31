"""The two ways to reach the board: the USB cable, or Wi-Fi (see src/wifi_link.h)."""
import json, os, pathlib, socket, struct, time

PORT = os.environ.get("NIB_PORT", "/dev/serial/by-id/usb-1a86_USB_Serial-if00-port0")
CONFIG = pathlib.Path.home() / ".config/nib/wifi.json"  # holds the key: owner only
TCP_PORT = 4747

def open_serial():
    import serial
    p = serial.Serial()
    p.port, p.baudrate, p.timeout, p.write_timeout = PORT, 460800, 1, 2
    p.dtr = p.rts = False  # leave the board's reset lines alone
    p.exclusive = True
    p.open()
    return p

def ask(port, line, prefix, wait=3):
    """Sends one command over the cable and returns the first answer starting with prefix, or ""."""
    port.reset_input_buffer()
    port.write(line.encode() + b"\n")
    end = time.time() + wait
    while time.time() < end:
        answer = port.readline().decode(errors="replace").strip()
        if answer.startswith(prefix):
            return answer
    return ""

class NotNib(OSError):
    pass

def check_is_nib(port, wait=8):
    """Many boards share this USB chip. Nothing about you is sent until this one answers as Nib."""
    end = time.time() + wait  # opening the port restarts the board, so give it time to boot
    while time.time() < end:
        if ask(port, "info", "screen=", 1):
            return
    raise NotNib(f"the device on {PORT} does not answer like Nib")

def plugged():
    """Identifies what is on the port now, or None. Changes when something is plugged in again."""
    try:
        return os.stat(PORT).st_ctime_ns
    except OSError:
        return None

class Usb:
    name = "USB"

    def __init__(self):
        self.port = open_serial()
        try:
            check_is_nib(self.port)
        except OSError:
            self.port.close()
            raise

    def send(self, line):
        self.port.write(line.encode() + b"\n")
        self.port.reset_input_buffer()

    def close(self):
        self.port.close()

def seal(key, challenge, count, data, iv=None):
    """One message as it goes on the wire."""
    from cryptography.hazmat.primitives.ciphers.aead import AESGCM
    iv = iv or os.urandom(12)
    body = iv + AESGCM(key).encrypt(iv, data, challenge + struct.pack(">I", count))
    return struct.pack(">H", len(body)) + body

def exactly(sock, n):
    data = b""
    while len(data) < n:
        part = sock.recv(n - len(data))
        if not part:
            raise OSError("the board closed the connection")
        data += part
    return data

class Wifi:
    name = "Wi-Fi"

    def __init__(self, config=None):
        config = config or json.loads(CONFIG.read_text())
        self.key, self.count = bytes.fromhex(config["key"]), 0
        error = OSError("no address for the board")
        for host in (config.get("name", "") + ".local", config.get("ip", "")):
            try:
                self.sock = socket.create_connection((host, config.get("port", TCP_PORT)), timeout=4)
                break
            except OSError as e:
                error = e
        else:
            raise error
        self.challenge = exactly(self.sock, 8)

    def send(self, line):
        self.sock.sendall(seal(self.key, self.challenge, self.count, line.encode()))
        self.count += 1
        if exactly(self.sock, 1) != b"\x01":
            raise OSError("unexpected answer from the board")

    def close(self):
        self.sock.close()

_not_nib = None  # plugged() of a device that did not answer: opening it again would only reboot it

def cable():
    """A connection over USB, or an OSError. A stranger is left alone until it is plugged in again."""
    global _not_nib
    here = plugged()
    if here is not None and here == _not_nib:
        raise NotNib(f"the device on {PORT} is not Nib; unplug it, or restart the bridge after flashing it")
    try:
        return Usb()
    except NotNib:
        _not_nib = here
        raise

def connect():
    """The cable when it is there, otherwise Wi-Fi if it has been set up."""
    if os.path.exists(PORT) or not CONFIG.exists():
        try:
            return cable()
        except OSError:
            if not CONFIG.exists():
                raise
    return Wifi()
