"""Tests for the computer side, on made-up log files. Run: python3 -m unittest discover tests"""
import json, os, pathlib, subprocess, sys, tempfile, time, unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "host"))
import agents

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

if __name__ == "__main__":
    unittest.main()
