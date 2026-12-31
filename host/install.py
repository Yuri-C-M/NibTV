#!/usr/bin/env python3
"""Adds Nib's Claude Code hooks, status line and user service. --remove takes them out again."""
import json, os, pathlib, shlex, shutil, subprocess, sys, time

ROOT = pathlib.Path(__file__).resolve().parent.parent
HOME = pathlib.Path.home()
SETTINGS = HOME / ".claude/settings.json"
UNIT = HOME / ".config/systemd/user/nib.service"
# "|| true": a missing script must never block a tool call.
CMD = f"python3 {shlex.quote(str(ROOT / 'host/nib_hook.py'))} 2>/dev/null || true"
EVENTS = ("UserPromptSubmit", "PreToolUse", "PostToolUse", "PostToolUseFailure", "PermissionRequest", "Notification",
          "Elicitation", "ElicitationResult", "PreCompact", "PostCompact", "Stop", "StopFailure", "SessionEnd")
remove = "--remove" in sys.argv

cfg = json.loads(SETTINGS.read_text()) if SETTINGS.exists() else {}
if SETTINGS.exists():
    shutil.copy2(SETTINGS, SETTINGS.with_name(f"settings.json.before-nib-{int(time.time())}"))
hooks = cfg.setdefault("hooks", {})
for ev in EVENTS:
    groups = [g for g in hooks.get(ev, []) if not any("nib_hook.py" in h.get("command", "") for h in g.get("hooks", []))]
    if not remove:
        groups.append({"hooks": [{"type": "command", "command": CMD, "timeout": 5}]})
    if groups:
        hooks[ev] = groups
    else:
        hooks.pop(ev, None)
# The status line is only set when nobody else is using it.
STATUS = f"python3 {shlex.quote(str(ROOT / 'host/nib_status.py'))}"
mine = "nib_status.py" in cfg.get("statusLine", {}).get("command", "")
if remove and mine:
    del cfg["statusLine"]
elif not remove and (mine or "statusLine" not in cfg):
    cfg["statusLine"] = {"type": "command", "command": STATUS}
elif not remove:
    print("left your own status line alone; Claude usage will not reach Nib")
# Written beside the real file and moved into place, so it is never left half written.
# resolve(): settings kept in a dotfiles folder stay a link to there.
real = SETTINGS.resolve()
real.parent.mkdir(parents=True, exist_ok=True)
tmp = real.with_name(real.name + ".nib-tmp")
tmp.write_text(json.dumps(cfg, indent=2) + "\n")
if real.exists():
    shutil.copymode(real, tmp)
tmp.replace(real)

def ctl(*a):
    subprocess.run(["systemctl", "--user", *a], check=False)

if remove:
    ctl("disable", "--now", "nib")
    UNIT.unlink(missing_ok=True)
else:
    UNIT.parent.mkdir(parents=True, exist_ok=True)
    port = f'Environment="NIB_PORT={os.environ["NIB_PORT"]}"\n' if os.environ.get("NIB_PORT") else ""
    UNIT.write_text(f"""[Unit]
Description=Nib TV bridge

[Service]
{port}ExecStart="{ROOT}/.venv/bin/python" "{ROOT}/host/nibd.py"
Restart=on-failure

[Install]
WantedBy=default.target
""")
    ctl("daemon-reload")
    ctl("enable", "--now", "nib")
print("removed" if remove else "installed")
