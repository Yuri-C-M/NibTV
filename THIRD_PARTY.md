# Third-party material

| What | Where | Licence (texts in `third_party/`) |
|---|---|---|
| Adwaita Sans (based on Inter), rasterised | `src/fonts.h` | SIL Open Font License 1.1, `AdwaitaSans-OFL.txt` |
| LovyanGFX | built into the firmware | FreeBSD and others, `LovyanGFX.txt` |
| ArduinoJson | built into the firmware | MIT, `ArduinoJson.txt` |
| Arduino core for ESP32 (with ESP-IDF, Apache 2.0) | built into the firmware | LGPL 2.1, `LGPL-2.1.txt`; all source needed to rebuild is here |
| esptool-js 0.8.1 | `web/vendor/` | Apache 2.0, `web/vendor/esptool-js.LICENSE` |
| pako, atob-lite, esp-flasher-stub | inside the esptool-js bundle | `pako.txt`, `atob-lite.txt`, `esp-flasher-stub.txt` |
| cryptography, pyserial, Pillow, PlatformIO, esptool | installed by `setup.sh` | their own |
| Board pin map | `src/main.cpp` | facts documented by [areimel/esp32-project-template](https://github.com/areimel/esp32-project-template) |

No wallpapers are included. `tools/crop_art.py` cuts them from the copy of Omarchy installed
on your own computer. Some of those pictures show other people's work or trademarks, so do
not redistribute the crops or a firmware image that contains them.

Claude, Codex, Copilot, Gemini and pi are names of their owners' products. This project is
not affiliated with or endorsed by any of them, and its creatures are original designs.
