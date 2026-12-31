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

class Usb:
    name = "USB"

    def __init__(self):
        self.port = open_serial()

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

def connect():
    """The cable when it is there, otherwise Wi-Fi if it has been set up."""
    if os.path.exists(PORT) or not CONFIG.exists():
        try:
            return Usb()
        except OSError:
            if not CONFIG.exists():
                raise
    return Wifi()
