#!/usr/bin/env python3
"""Claude Code hook: records what each session is doing, for Nib. Prints nothing."""
import json, os, pathlib, sys, time

RUN = os.environ.get("XDG_RUNTIME_DIR")
STATE = pathlib.Path(RUN, "nib-sessions") if RUN else pathlib.Path(f"/tmp/nib-sessions-{os.getuid()}")

def main():
    e = json.load(sys.stdin)
    event, sid = e.get("hook_event_name"), e.get("session_id", "")
    if not sid or "/" in sid:
        return
    STATE.mkdir(mode=0o700, exist_ok=True)
    if STATE.stat().st_uid != os.getuid():  # someone else made it first, in a shared folder
        return
    f = STATE / f"{sid}.json"
    if event == "SessionEnd":
        f.unlink(missing_ok=True)
        return
    reset = 0  # Claude does not say when a limit lifts
    tool = e.get("tool_name")
    if event == "PreToolUse":
        state = "reply" if tool in ("AskUserQuestion", "ExitPlanMode") else "working"
    elif event in ("UserPromptSubmit", "PostToolUse", "PostToolUseFailure", "PostCompact", "ElicitationResult"):
        state = "thinking"
    elif event in ("PermissionRequest", "Elicitation"):
        state = "reply"
    elif event == "Notification" and e.get("notification_type") in ("permission_prompt", "elicitation_dialog", "agent_needs_input"):
        state = "reply"
    elif event == "PreCompact":
        state = "tidying"
    elif event == "Stop":
        state = "done"
    elif event == "StopFailure":
        spent = e.get("error") in ("rate_limit", "billing_error", "account_on_hold")
        state = "limit" if spent else "error"
    else:
        return
    tmp = f.with_suffix(f".{os.getpid()}")
    tmp.write_text(json.dumps({"state": state, "reset": reset, "at": time.time()}))
    tmp.replace(f)

try:
    main()
except Exception:
    pass  # never get in Claude's way
