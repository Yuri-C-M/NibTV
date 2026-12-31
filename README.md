# Nib TV

Desk companion for the NM-TV-154 (the "NerdMiner TV"). Hold the touch pad to change screen.

| Screen | Tap |
|---|---|
| Sessions: the most urgent one, and a list | - |
| Nursery: a creature for every open session | call the next one forward, with a berry and its card; then the usage cards |
| Desk: clock, CPU, RAM, temperature, battery, music | - |
| Hop | jump (hold to jump higher) |
| Stack | drop the block |
| Frame: Omarchy wallpapers with a clock | next picture |

### Creatures and states

The tool picks the creature (Claude Code: sprout, Codex: antenna bot, Copilot: cloud,
Antigravity: star, pi: mushroom stone) and the model picks its colour. They grow with the
time that model has worked. A berry is earned for every two minutes of work.

States: needs you, out of usage, error, stalled (no output for 4 minutes while thinking,
15 while running a tool), working, thinking, tidying memory, done, idle.

| Tool | Read from | Limits of it |
|---|---|---|
| Claude Code | hooks, `~/.claude/sessions`, transcripts | a usage limit shows when a request is refused; no reset time |
| Codex | the open rollout file | plan usage and reset time included |
| Copilot CLI | `~/.copilot/session-state` | built from an old log, not tried live |
| pi | `~/.pi/agent/sessions` | not tried live |
| Antigravity | process and file times | only working, done, idle |

### Usage decorations

| Decoration | Tool | Shows |
|---|---|---|
| Berry jar | Claude | what is left of the 5-hour and weekly limits, from the status line (`host/nib_status.py`) |
| Fish tank | Codex | the same, from its log |
| Pinwheel | Copilot | premium requests used this month (the allowance is not recorded) |
| Star lamp, mushroom light | Antigravity, pi | present while open; they record no usage |

    tools/demo.py                    # two minutes of made-up sessions showing every state
    python3 host/agents.py           # what the computer currently sees

Colours follow the current Omarchy theme.

    ~/pioenv/bin/pio run -t upload   # build and flash (stop the service first)
    python3 tools/crop_art.py        # first: cut the pictures from your Omarchy wallpapers
    .venv/bin/python tools/make_assets.py  # before the first build (writes art.bin), and after changing art/
    tools/preview.sh sheet.png       # render every screen on the computer
    python3 host/install.py          # hooks and service; --remove undoes it
    systemctl --user stop nib        # free the port for flashing or tools/shot.py

Original NMMiner firmware: `../tvminer-backup/` (4 MB, keep private). Restore with

    esptool.py --port /dev/serial/by-id/usb-1a86_USB_Serial-if00-port0 write_flash 0 <backup.bin>

If red and blue are swapped, send `rgb` to the board: `.venv/bin/python tools/shot.py rgb`.
