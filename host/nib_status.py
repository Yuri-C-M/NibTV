#!/usr/bin/env python3
"""Claude Code status line: shows plan usage and saves it for Nib."""
import json, os, pathlib, sys, time

FILE = pathlib.Path.home() / ".local/state/nib/claude_usage.json"

def span(seconds):
    m = max(0, int(seconds / 60))
    return f"{m}m" if m < 60 else f"{m // 60}h{m % 60:02d}" if m < 1440 else f"{m // 1440}d"

def main():
    e = json.load(sys.stdin)
    now = time.time()
    try:
        saved = json.loads(FILE.read_text())
    except (OSError, ValueError):
        saved = {}
    fresh = {k: v for k, v in (e.get("rate_limits") or {}).items()
             if k in ("five_hour", "seven_day") and v.get("used_percentage") is not None}
    if fresh:
        saved.update(fresh)
        FILE.parent.mkdir(parents=True, exist_ok=True)
        tmp = FILE.with_suffix(f".{os.getpid()}")
        tmp.write_text(json.dumps(saved))
        tmp.replace(FILE)
    parts = [(e.get("model") or {}).get("display_name", "Claude")]
    for key, label in (("five_hour", "5h"), ("seven_day", "week")):
        w = saved.get(key)
        if w and w.get("resets_at", 0) > now:
            parts.append(f"{label} {w['used_percentage']:.0f}% used, resets in {span(w['resets_at'] - now)}")
    context = (e.get("context_window") or {}).get("used_percentage")
    if context is not None:
        parts.append(f"context {context:.0f}%")
    print(" | ".join(parts))

try:
    main()
except Exception:
    print("Claude")
