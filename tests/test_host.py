"""Tests for the computer side, on made-up log files. Run: python3 -m unittest discover tests"""
import json, os, pathlib, shlex, socket, struct, subprocess, sys, tempfile, threading, time, unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "host"))
import agents
import doctor
import link

try:
    from cryptography.hazmat.primitives.ciphers.aead import AESGCM
except ImportError:
    AESGCM = None

def stamp(t):
    return time.strftime("%Y-%m-%dT%H:%M:%S.000Z", time.gmtime(t))

class Hook(unittest.TestCase):
    def run_hook(self, event, **extra):
        with tempfile.TemporaryDirectory() as d:
            done = subprocess.run([sys.executable, str(ROOT / "host/nib_hook.py")], text=True, capture_output=True,
                                  input=json.dumps({"hook_event_name": event, "session_id": "abc", **extra}),
                                  env={**os.environ, "XDG_RUNTIME_DIR": d})
            self.assertEqual((done.returncode, done.stdout), (0, ""))  # it must never disturb Claude
            f = pathlib.Path(d, "nib-sessions/abc.json")
            return json.loads(f.read_text())["state"] if f.exists() else None

    def test_states(self):
        for event, extra, want in (
                ("UserPromptSubmit", {}, "thinking"), ("PreToolUse", {"tool_name": "Bash"}, "working"),
                ("PreToolUse", {"tool_name": "AskUserQuestion"}, "reply"), ("PermissionRequest", {}, "reply"),
                ("PreCompact", {}, "tidying"), ("Stop", {}, "done"), ("StopFailure", {"error": "rate_limit"}, "limit"),
                ("StopFailure", {"error": "server_error"}, "error"), ("Notification", {"notification_type": "idle_prompt"}, None)):
            with self.subTest(event=event, **extra):
                self.assertEqual(self.run_hook(event, **extra), want)

    def test_broken_input_is_ignored(self):
        done = subprocess.run([sys.executable, str(ROOT / "host/nib_hook.py")], input="not json", text=True, capture_output=True)
        self.assertEqual((done.returncode, done.stdout), (0, ""))

class Doctor(unittest.TestCase):
    def test_hooks(self):
        def settings(command):
            return {"hooks": {"Stop": [{"hooks": [{"command": command}]}]}}
        self.assertIsNone(doctor.hook_problem(settings(f"python3 {shlex.quote(str(ROOT / 'host/nib_hook.py'))} || true")))
        self.assertIn("another copy", doctor.hook_problem(settings("python3 /elsewhere/host/nib_hook.py")))
        self.assertIn("not installed", doctor.hook_problem({}))
        self.assertRegex(doctor.wanted_version(), r"^\d+\.\d+\.\d+$")

class Codex(unittest.TestCase):
    def state(self, *events):
        with tempfile.NamedTemporaryFile("w", suffix=".jsonl") as f:
            for kind, payload in events:
                f.write(json.dumps({"timestamp": stamp(time.time() - 10), "type": kind, "payload": payload}) + "\n")
            f.flush()
            return agents.codex_state(f.name, time.time())

    def test_turn(self):
        start = ("event_msg", {"type": "task_started"})
        call = ("response_item", {"type": "function_call", "call_id": "1", "name": "shell", "arguments": "{}"})
        self.assertEqual(self.state(start)[1], "thinking")
        self.assertEqual(self.state(start, call)[1], "working")
        self.assertEqual(self.state(start, call, ("event_msg", {"type": "task_complete"}))[1], "done")

    def test_question_waits_for_you(self):
        ask = ("response_item", {"type": "function_call", "call_id": "1", "name": "request_user_input"})
        self.assertEqual(self.state(("event_msg", {"type": "task_started"}), ask)[1], "reply")

    def test_usage_ignores_the_windowless_record(self):
        window = {"used_percent": 40, "resets_at": time.time() + 3600}
        real = ("event_msg", {"type": "token_count", "rate_limits": {"primary": window}})
        empty = ("event_msg", {"type": "token_count", "rate_limits": {"primary": None, "secondary": None}})
        self.assertEqual(self.state(real, empty)[3], 40)

class Rules(unittest.TestCase):
    def test_silence_and_age(self):
        self.assertEqual(agents.settle("thinking", 0, 0, agents.STALL_THINKING + 1), "stalled")
        self.assertEqual(agents.settle("working", 0, 0, agents.STALL_THINKING + 1), "working")
        self.assertEqual(agents.settle("done", 0, 0, agents.DONE_FOR + 1), "idle")

    def test_model_names(self):
        self.assertEqual(agents.pretty_claude("claude-opus-5-6"), "Opus 5.6")
        self.assertEqual(agents.pretty_claude("claude-fable-5-20260101"), "Fable 5")
        self.assertEqual(agents.pretty_claude(""), "Claude")

    def test_a_window_that_has_reset_is_full_again(self):
        m = agents.meter("codex", (99, 100), (50, 10000), now=200)
        self.assertEqual((m["a"], m["b"], m["br"]), (0, 50, 163))

@unittest.skipUnless(AESGCM, "needs the cryptography package")
class WifiLink(unittest.TestCase):
    def test_talks_to_a_stand_in_board(self):
        key, challenge, heard = os.urandom(32), os.urandom(8), []
        server = socket.create_server(("127.0.0.1", 0))

        def board():
            conn, _ = server.accept()
            with conn:
                conn.sendall(challenge)
                for count in range(2):
                    body = link.exactly(conn, struct.unpack(">H", link.exactly(conn, 2))[0])
                    heard.append(AESGCM(key).decrypt(body[:12], body[12:], challenge + struct.pack(">I", count)))
                    conn.sendall(b"\x01")

        t = threading.Thread(target=board)
        t.start()
        w = link.Wifi({"key": key.hex(), "name": "no-such-board", "ip": "127.0.0.1", "port": server.getsockname()[1]})
        w.send("one")
        w.send("two")
        t.join(5)
        w.close()
        server.close()
        self.assertEqual(heard, [b"one", b"two"])

if __name__ == "__main__":
    unittest.main()
