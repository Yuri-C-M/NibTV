# Nib TV

A tiny desk companion that turns an **NM-TV-154** (the "NerdMiner TV" mini miner) into a
nursery for your AI coding sessions. Every open session is a creature: it works when the
session works, waves when it needs a reply and sleeps when the plan runs out.

![Screens](docs/screens.png)

## What you need

- An NM-TV-154: classic ESP32, 4 MB flash, 240x240 ST7789, one touch pad, CH340 USB.
  The look-alike ESP32-C2 and ESP8266 mini TVs are **not** supported.
- Linux with systemd and Python 3.11 or newer. Developed on [Omarchy](https://omarchy.org);
  elsewhere it uses built-in colours and pictures.
- Any of: Claude Code, Codex, Copilot CLI, pi, Antigravity.

## Install

**Back up the original firmware first.** The miner firmware is licensed per device, and a
full backup is the way back to it. It may hold your Wi-Fi password and wallet, so keep it private.

    esptool.py --port PORT read_flash 0 0x400000 stock-backup.bin    # before anything else

    ./setup.sh            # installs tools and builds
    ./setup.sh flash      # writes the board
    ./setup.sh install    # Claude Code hooks, status line and the background bridge

`PORT` is usually `/dev/serial/by-id/usb-1a86_USB_Serial-if00-port0`. If you get "permission
denied", add yourself to the group that owns it (`uucp` or `dialout`) and log in again.
The build flashes only a CH340 port, so other ESP32 boards you have plugged in are left alone.
Set `NIB_PORT` if the bridge should use a different one.

To go back: `esptool.py --port PORT write_flash 0 stock-backup.bin`.

## Browser installer

`web/` is a page that backs up, installs and restores the board from Chrome or Edge, with
nothing to set up first. It writes a build with the project's own three pictures; your
wallpapers are never included.

    python3 tools/make_web.py              # build it
    python3 -m http.server -d web 8000     # then open http://localhost:8000

To publish it with GitHub Pages, set Pages to "GitHub Actions" in the repository settings and
run the **Browser installer** workflow. The page only appears when you do both, and a Pages
site is public.

## Using it

Hold the touch pad to change screen.

On **Settings**, tap to start editing. Then tap moves down the list and hold changes the
highlighted value; hold on Done to finish. It covers the colour theme (the computer's own, or one of 11 built in), brightness, dimming at night (22:00 to
07:00), sleeping when the computer has been away for five minutes, the flash when a session needs you, the slideshow speed and which screens are shown.

| Screen | Tap |
|---|---|
| Sessions: the most urgent one, and a list | show the next three sessions |
| Nursery: a creature for every open session | call the next one forward, with a berry and its card; then the usage cards |
| Desk: clock, CPU, RAM, temperature, battery, music | - |
| Hop | jump (hold to jump higher) |
| Stack | drop the block |
| Frame: pictures with a clock (your Omarchy wallpapers, or your own) | next picture |
| Settings | start editing |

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

## Themes

By default the board wears your desktop's colours. Settings also has these built in:

![The nursery in each built-in theme](docs/themes.png)

## Wi-Fi mode

With the board still plugged into the computer, after installing:

    .venv/bin/python host/wifi.py setup

It asks for your network name and password (2.4 GHz only; add `--this-network` to use the one
this computer is on, read from NetworkManager), sends them to the board over the
cable and saves a shared key in `~/.config/nib/wifi.json`. After that the board can run from
any USB charger within range. The bridge uses the cable when it is plugged into this computer
and Wi-Fi when it is not. `wifi.py status`, `test` and `off` do what they say.

Updates are encrypted and authenticated with AES-256-GCM, and a recorded one cannot be replayed.
The Wi-Fi password and the key are stored unencrypted in the board's flash, so treat a board
you give away, or a flash backup, as holding them; run `wifi.py off` first.

## If nothing shows up

    ./setup.sh doctor

It checks the computer, the board and the link between them, and says what to do.

## Privacy and what it changes

The bridge reads session state, session titles, model names and usage figures from files on
your computer and sends them to the board over USB, or encrypted over your own network. It reads logs that contain your
conversations, but sends none of that text. Nothing leaves your local network.

`./setup.sh install` adds hooks and a status line to `~/.claude/settings.json` (a copy of the
old file is kept beside it, and a status line you already have is left alone) and a `nib`
user service. `./setup.sh uninstall` takes them out.

## Developing

    tools/check.sh                   # tests, warnings and a render of every screen
    tools/preview.sh sheet.png       # see the screens without the board
    tools/demo.py                    # two minutes of made-up sessions on the board
    python3 host/agents.py           # what the computer currently sees
    systemctl --user stop nib        # free the port for flashing or tools/shot.py

The screens are plain C++ with no hardware code (`src/app.h`, `nursery.h`, `games.h`,
`gfx.h`), so they run on a computer as they do on the board. `src/main.cpp` is the hardware.
To support another tool, add a reader to `host/agents.py` and its name to `TOOL_KEYS` in
`src/nib.h`. The message between computer and board is described in `src/update.h`.

Pictures in `art/` (PNG or JPG, named `theme~title.png`, 26 at most) are used by the Frame
screen. If red and blue look swapped on your panel: `.venv/bin/python tools/shot.py rgb`.

MIT licensed, see [LICENSE](LICENSE). Fonts and libraries: see [THIRD_PARTY.md](THIRD_PARTY.md).
