"""Tests for the computer side, on made-up log files. Run: python3 -m unittest discover tests"""
import json, os, pathlib, shlex, socket, struct, subprocess, sys, tempfile, threading, time, unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "host"))
import agents
import doctor
import link
import nibd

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

class Install(unittest.TestCase):
    """Runs the real installer against a pretend home folder."""
    def test_install_and_remove_leave_your_settings_alone(self):
        mine = {"model": "opus", "statusLine": {"type": "command", "command": "my-line"},
                "hooks": {"Stop": [{"hooks": [{"type": "command", "command": "my-hook"}]}]}}
        with tempfile.TemporaryDirectory() as d:
            home = pathlib.Path(d)
            (home / "bin").mkdir()
            (home / "bin/systemctl").write_text("#!/bin/sh\n")  # never touch the real service
            (home / "bin/systemctl").chmod(0o755)
            (home / "dotfiles.json").write_text(json.dumps(mine))
            (home / "dotfiles.json").chmod(0o600)
            (home / ".claude").mkdir()
            settings = home / ".claude/settings.json"
            settings.symlink_to(home / "dotfiles.json")
            env = {**os.environ, "HOME": d, "PATH": f"{d}/bin:{os.environ['PATH']}"}
            def run(*args):
                subprocess.run([sys.executable, str(ROOT / "host/install.py"), *args], env=env, check=True, capture_output=True)
                return json.loads(settings.read_text())

            run()
            done = run()  # installing twice adds nothing twice
            self.assertEqual(len(done["hooks"]["Stop"]), 2)
            self.assertIsNone(doctor.hook_problem(done))
            self.assertEqual(done["statusLine"]["command"], "my-line")
            self.assertEqual(run("--remove"), mine)
            self.assertTrue(settings.is_symlink())
            self.assertEqual((home / "dotfiles.json").stat().st_mode & 0o777, 0o600)

class Cable(unittest.TestCase):
    def test_a_stranger_on_the_port_is_opened_once(self):
        opened = []
        class Stranger:
            def __init__(self):
                opened.append(1)
                raise link.NotNib("no answer")
        saved = link.Usb, link.plugged, link._not_nib
        link.Usb, link.plugged, link._not_nib = Stranger, lambda: 111, None
        try:
            for _ in range(3):
                self.assertRaises(link.NotNib, link.cable)
            self.assertEqual(len(opened), 1)
            link.plugged = lambda: 222  # plugged in again
            self.assertRaises(link.NotNib, link.cable)
            self.assertEqual(len(opened), 2)
        finally:
            link.Usb, link.plugged, link._not_nib = saved

class HostileFiles(unittest.TestCase):
    """Other programs write these files. Odd contents must not take the bridge down."""
    def test_one_bad_claude_session_does_not_hide_the_rest(self):
        with tempfile.TemporaryDirectory() as d:
            sessions = pathlib.Path(d, ".claude/sessions")
            sessions.mkdir(parents=True)
            (sessions / "bad.json").write_text('{"pid": {}, "sessionId": "x"}')
            (sessions / "worse.json").write_text("[1,")
            (sessions / "good.json").write_text(json.dumps({"pid": os.getpid(), "sessionId": "ok", "name": 7, "updatedAt": "soon"}))
            old, agents.HOME = agents.HOME, pathlib.Path(d)
            try:
                found = list(agents.claude({os.getpid(): "claude"}, time.time()))
            finally:
                agents.HOME = old
        self.assertEqual([(s["id"], s["name"]) for s in found], [("ok", "?")])

    def test_the_message_always_fits_the_board(self):
        s = [dict(agents.session("é" * 30, "copilot", "\x01" * 20, '"\\' * 40, "thinking", 0, 10**7, 10**9, 10**12), stage=3)
             for _ in range(8)]
        line = json.dumps({"agents": nibd.packed(s), "song": nibd.plain("\x02" * 99, 60),
                           "usage": [agents.meter(t, (99, 10**10), (99, 10**10), 10**6) for t in ("claude", "codex", "copilot", "gemini", "pi")]})
        self.assertLess(len(line), 4000)

    def test_timestamps_are_utc_in_summer_too(self):
        code = ("import sys; sys.path.insert(0, sys.argv[1]); import agents; "
                "print(agents.stamp({'timestamp': '2026-07-01T12:00:00Z'}, 0))")
        out = subprocess.run([sys.executable, "-c", code, str(ROOT / "host")], env={**os.environ, "TZ": "Europe/Lisbon"},
                             capture_output=True, text=True, check=True).stdout
        self.assertEqual(float(out), 1782907200)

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

@unittest.skipUnless(os.environ.get("NIB_UPDATE_BIN"), "built by tools/check.sh")
class Contract(unittest.TestCase):
    """What the bridge sends, as the board reads it."""
    def board(self, *lines, flag=()):
        done = subprocess.run([os.environ["NIB_UPDATE_BIN"], *flag], input="\n".join(lines) + "\n",
                              text=True, capture_output=True, timeout=300)
        self.assertEqual(done.returncode, 0, done.stderr[-2000:])
        return done.stdout.splitlines()

    def message(self):
        found = [agents.session("0123456789abcdef", "codex", "GPT 6 with a very long name", "A title that goes on and on, \"quoted\"",
                                "working", 100, 160, usage=40)]
        found[0]["stage"] = 2
        return json.dumps({"time": 1800000000, "cpu": 12, "bat": -1, "song": "La la", "agents": nibd.packed(found),
                           "usage": [agents.meter("claude", (25, 0), (50, 0)), agents.meter("copilot", count=7)],
                           "theme": [1, 2, 3, 4, 5, 6, 7, 8]}, separators=(",", ":"))

    def test_round_trip(self):
        self.assertEqual(self.board(self.message()), [
            'cpu=12 bat=-1 song=La la n=1 [456789abcdef A title that goes on and on GPT 6 with a ve 1 working 2 40]'
            ' {claude 25 50 -1} {copilot -1 -1 7}'])

    def test_other_lines_are_ignored(self):
        self.assertEqual(self.board("5", "{}", "not json", '{"time":"soon"}'), ["ignored"] * 4)

    def test_damaged_lines_do_not_crash_it(self):
        self.assertEqual(self.board(self.message(), flag=["--fuzz"]), ["survived"])

if __name__ == "__main__":
    unittest.main()
