"""Finds the AI coding sessions open on this computer and what each one is doing.

Reads only state, model names, folder names and usage figures; no conversation text leaves
this module. States: thinking, working, reply, done, idle, stalled, limit, error, tidying."""
import glob, json, os, pathlib, re, time

HOME = pathlib.Path.home()
RUN = os.environ.get("XDG_RUNTIME_DIR")
HOOKS = pathlib.Path(RUN, "nib-sessions") if RUN else pathlib.Path(f"/tmp/nib-sessions-{os.getuid()}")

STALL_THINKING = 240   # seconds with nothing written while the model should be answering
STALL_WORKING = 900    # a single tool may honestly run a long time
DONE_FOR = 300         # then a finished session counts as idle and goes to play

def processes():
    """pid -> program name, looking through node/python wrappers."""
    out = {}
    for d in glob.glob("/proc/[0-9]*"):
        try:
            if os.stat(d).st_uid != os.getuid():
                continue
            argv = pathlib.Path(d, "cmdline").read_bytes().split(b"\0")
        except OSError:
            continue
        if not argv or not argv[0]:
            continue
        name = os.path.basename(argv[0].decode(errors="replace"))
        if name in ("node", "bun", "python", "python3") and len(argv) > 1:
            name = os.path.basename(argv[1].decode(errors="replace")).removesuffix(".js")
        out[int(d[6:])] = name
    return out

def in_terminal(pid):
    """False for helpers and version checks that nobody is sitting at."""
    try:
        return pathlib.Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()[4] != "0"
    except (OSError, IndexError):
        return False

def open_files(pid, pattern):
    found = set()
    for fd in glob.glob(f"/proc/{pid}/fd/*"):
        try:
            target = os.readlink(fd)
        except OSError:
            continue
        if re.search(pattern, target):
            found.add(target)
    return found

def cwd_name(pid):
    try:
        return os.path.basename(os.readlink(f"/proc/{pid}/cwd")) or "/"
    except OSError:
        return "?"

_tails = {}
def tail(path, size=262144):
    """The last JSON lines of a log, re-read only when it has changed."""
    try:
        st = os.stat(path)
    except OSError:
        return []
    key = (st.st_mtime_ns, st.st_size)
    if _tails.get(path, (None,))[0] != key:
        _tails[path] = (key, _read_tail(path, size))
    return _tails[path][1]

def _read_tail(path, size):
    try:
        with open(path, "rb") as f:
            f.seek(0, 2)
            f.seek(max(0, f.tell() - size))
            data = f.read().split(b"\n")
    except OSError:
        return []
    out = []
    for line in data:
        try:
            out.append(json.loads(line))
        except ValueError:
            pass
    return out

def mtime(path):
    try:
        return os.path.getmtime(path)
    except OSError:
        return 0

def settle(state, since, last_write, now):
    """Turns silence into 'stalled' and an old 'done' into 'idle'."""
    quiet = now - max(since, last_write)
    if state == "thinking" and quiet > STALL_THINKING:
        return "stalled"
    if state == "working" and quiet > STALL_WORKING:
        return "stalled"
    if state == "done" and now - since > DONE_FOR:
        return "idle"
    return state

def session(sid, tool, model, name, state, since, now, usage=-1, reset=0):
    return {"id": sid, "tool": tool, "model": model, "name": name, "state": state,
            "age": max(0, int(now - since)), "usage": usage, "reset": max(0, int((reset - now) / 60)) if reset else 0}

# ---- Claude Code ----
def pretty_claude(model):
    m = re.match(r"claude-([a-z]+)-(\d+)(?:-(\d{1,2}))?(?!\d)", model or "")
    return f"{m[1].title()} {m[2]}{'.' + m[3] if m[3] else ''}" if m else "Claude"

def claude(procs, now):
    for f in glob.glob(str(HOME / ".claude*/sessions/*.json")):
        try:
            s = json.load(open(f))
            pid, sid = s["pid"], s["sessionId"]
        except (OSError, ValueError, KeyError):
            continue
        if pid not in procs:
            continue
        logs = glob.glob(str(pathlib.Path(f).parents[1] / "projects/*" / f"{sid}.jsonl"))
        log = logs[0] if logs else ""
        entries = tail(log) if log else []
        model = next((e["message"]["model"] for e in reversed(entries)
                      if e.get("type") == "assistant" and str(e.get("message", {}).get("model", "")).startswith("claude")), "")
        try:
            hook = json.load(open(HOOKS / f"{sid}.json"))
        except (OSError, ValueError):
            hook = {}
        busy = s.get("status") == "busy"
        state = hook.get("state") or ("thinking" if busy else "idle")
        since = hook.get("at") or s.get("statusUpdatedAt", s.get("updatedAt", 0)) / 1000
        # The session's own status settles cases the hooks miss, such as pressing Esc.
        if not busy and state in ("thinking", "working", "tidying") and now - since > 5:
            state = "done"
        if s.get("status") == "waiting":
            state = "reply"
        yield session(sid, "claude", pretty_claude(model), s.get("name") or os.path.basename(s.get("cwd", "?")),
                      settle(state, since, mtime(log), now), since, now, reset=hook.get("reset", 0))

# ---- Codex ----
def stamp(entry, default):
    try:
        return time.mktime(time.strptime(entry["timestamp"][:19], "%Y-%m-%dT%H:%M:%S")) - time.timezone
    except (KeyError, ValueError):
        return default

def codex_state(path, now):
    state, since, model, usage, reset = "idle", mtime(path), "Codex", -1, 0
    pending, reviewer = {}, "user"
    for e in tail(path, 1048576):
        p = e.get("payload") or {}
        kind = p.get("type", e.get("type"))
        model = p.get("model") or model
        if e.get("type") == "turn_context":
            reviewer = p.get("approvals_reviewer", reviewer)
        elif kind == "task_started":
            state, since, pending = "thinking", stamp(e, since), {}
        elif kind in ("task_complete", "turn_aborted"):
            state, since, pending = "done", stamp(e, since), {}
        elif kind in ("function_call", "custom_tool_call"):
            args = str(p.get("arguments") or p.get("input") or "")
            asks = p.get("name") == "request_user_input" or (reviewer == "user" and "require_escalated" in args)
            pending[p.get("call_id")] = (asks, stamp(e, since))
        elif kind in ("function_call_output", "custom_tool_call_output"):
            pending.pop(p.get("call_id"), None)
        elif kind == "context_compacted":
            state = "thinking"
        elif kind in ("error", "stream_error"):
            text = (str(p.get("codex_error_info", "")) + str(p.get("message", ""))).lower()
            limited = any(w in text for w in ("usage_limit", "usage limit", "quota", "credit"))
            if kind == "error":
                state, since = ("limit" if limited else "error"), stamp(e, since)
        elif kind == "token_count" and p.get("rate_limits"):
            r = p["rate_limits"]
            if not (r.get("primary") or r.get("secondary") or r.get("rate_limit_reached_type")):
                continue  # a second, windowless record follows the real figures
            windows = [w for w in (r.get("primary"), r.get("secondary")) if w and w.get("resets_at", 0) > now]
            if windows:
                worst = max(windows, key=lambda w: w.get("used_percent", 0))
                usage, reset = int(worst.get("used_percent", 0)), worst.get("resets_at", 0)
            else:
                usage, reset = -1, 0
            spent = usage >= 100 or r.get("rate_limit_reached_type")
            if spent and not (r.get("credits") or {}).get("has_credits"):
                state, since = "limit", stamp(e, since)
    if state == "thinking" and pending:
        state = "working"
        asking = [t for asks, t in pending.values() if asks]
        if asking and now - asking[0] > 2:
            state, since = "reply", asking[0]
    return model, state, since, usage, reset

def codex_titles():
    return {e.get("id"): e.get("thread_name") for e in tail(str(HOME / ".codex/session_index.jsonl"))}

def codex(procs, now):
    titles = codex_titles()
    for pid, name in procs.items():
        if name != "codex":
            continue
        threads = []
        for path in open_files(pid, r"/sessions/.*rollout-.*\.jsonl$"):
            first = next(iter(open(path, errors="replace")), "{}")
            try:
                meta = json.loads(first).get("payload", {})
            except ValueError:
                continue
            if meta.get("thread_source", "user") == "user":  # not the helpers it spawns
                threads.append((mtime(path), path, meta))
        if threads:  # one terminal is one pet: the thread written to last
            _, path, meta = max(threads)
            model, state, since, usage, reset = codex_state(path, now)
            yield session(meta.get("id", path[-41:-6]), "codex", model.replace("gpt-", "GPT "), titles.get(meta.get("id")) or cwd_name(pid),
                          settle(state, since, mtime(path), now), since, now, usage, reset)

# ---- GitHub Copilot CLI ----
def copilot(procs, now):
    for d in glob.glob(str(HOME / ".copilot/session-state/*")):
        locks = [int(m[1]) for f in glob.glob(f"{d}/inuse.*.lock") if (m := re.search(r"inuse\.(\d+)\.lock$", f))]
        pid = next((p for p in locks if p in procs), None)
        if pid is None:
            pid = next((p for p, n in procs.items() if n == "copilot" and open_files(p, re.escape(d))), None)
        if pid is None:
            continue
        log = f"{d}/events.jsonl"
        state, since, model, running = "idle", mtime(log), "Copilot", set()
        for e in tail(log):
            kind, data = e.get("type", ""), e.get("data") or {}
            at = stamp(e, since)
            model = data.get("newModel") or data.get("model") or model
            if kind in ("user.message", "assistant.turn_start"):
                state, since = "thinking", at
            elif kind == "tool.execution_start":
                running.add(data.get("toolCallId"))
                state, since = ("reply" if data.get("toolName") == "ask_user" else "working"), at
            elif kind == "tool.execution_complete":
                running.discard(data.get("toolCallId"))
                state, since = "thinking", at
            elif kind == "permission.requested":
                state, since = "reply", at
            elif kind in ("assistant.turn_end", "abort") and not running:
                state, since = "done", at
            elif kind == "session.error":
                text = json.dumps(data).lower()
                state, since = ("limit" if "quota" in text or "rate" in text else "error"), at
            elif kind == "session.compaction_start":
                state, since = "tidying", at
        yield session(os.path.basename(d), "copilot", model, cwd_name(pid), settle(state, since, mtime(log), now), since, now)

# ---- pi ----
def pi(procs, now):
    for pid, name in procs.items():
        if name != "pi" or not in_terminal(pid):
            continue
        folder = cwd_name(pid)
        logs = glob.glob(str(HOME / f".pi/agent/sessions/*{folder}*/*.jsonl"))
        log = max(logs, key=mtime) if logs else ""
        state, since, model = "idle", mtime(log) or now, "pi"
        for e in tail(log) if log else []:
            m = e.get("message") or {}
            at = stamp(e, since)
            model = m.get("model") or e.get("modelId") or model
            if m.get("role") == "user" or m.get("role") == "toolResult":
                state, since = "thinking", at
            elif m.get("role") == "assistant":
                reason = m.get("stopReason")
                state, since = {"toolUse": "working", "error": "error"}.get(reason, "done"), at
                if reason == "error" and re.search("limit|quota|credit", str(m.get("errorMessage", "")), re.I):
                    state = "limit"
        yield session(f"pi-{pid}", "pi", model, folder, settle(state, since, mtime(log), now), since, now)

# ---- Antigravity (Gemini) ----
def gemini(procs, now):
    # Its files do not say what it is doing, only that it is open and when it last wrote.
    for pid, name in procs.items():
        if name not in ("agy", "antigravity", "gemini") or not in_terminal(pid):
            continue
        written = max(map(mtime, glob.glob(str(HOME / ".gemini/antigravity-cli/conversations/*"))), default=0)
        state = "working" if now - written < 20 else "done" if now - written < DONE_FOR else "idle"
        yield session(f"gemini-{pid}", "gemini", "Gemini", cwd_name(pid), state, written or now, now)

ORDER = {"reply": 0, "limit": 1, "error": 2, "stalled": 3, "working": 4, "thinking": 5, "tidying": 6, "done": 7, "idle": 8}

def sessions(now=None):
    now = now or time.time()
    procs, found = processes(), []
    for source in (claude, codex, copilot, pi, gemini):
        try:
            found += list(source(procs, now))
        except Exception as e:  # one tool changing its format must not hide the others
            print(f"{source.__name__}: {type(e).__name__}: {e}", flush=True)
    return sorted(found, key=lambda s: (ORDER.get(s["state"], 9), s["age"]))[:8]

# ---- how much of each plan is left ----
def meter(tool, short=None, long=None, count=-1, now=0):
    """short and long are (percent used, unix reset time). -1 means no figure."""
    out = {"t": tool, "a": -1, "ar": 0, "b": -1, "br": 0, "c": count}
    for key, window in (("a", short), ("b", long)):
        if window:
            used, reset = window
            over = reset and reset <= now  # the window has rolled over since it was read
            out[key] = 0 if over else int(round(used))
            out[key + "r"] = 0 if over or not reset else int((reset - now) / 60)
    return out

def claude_usage(now):
    try:
        d = json.loads((HOME / ".local/state/nib/claude_usage.json").read_text())
    except (OSError, ValueError):
        return None
    pick = lambda k: (d[k]["used_percentage"], d[k].get("resets_at", 0)) if k in d else None
    return meter("claude", pick("five_hour"), pick("seven_day"), now=now)

def codex_usage(now):
    logs = sorted(glob.glob(str(HOME / ".codex/sessions/*/*/*/*.jsonl")), key=mtime, reverse=True)
    for path in logs[:4]:
        for e in reversed(tail(path, 1048576)):
            r = (e.get("payload") or {}).get("rate_limits") or {}
            if r.get("primary") or r.get("secondary"):
                pick = lambda w: (w.get("used_percent", 0), w.get("resets_at", 0)) if w else None
                return meter("codex", pick(r.get("primary")), pick(r.get("secondary")), now=now)
    return None

def copilot_usage(now):
    """Premium requests this month, from this computer's logs. The allowance is not recorded."""
    month, total, seen = time.strftime("%Y-%m", time.gmtime(now)), 0, False
    for path in glob.glob(str(HOME / ".copilot/session-state/*/events.jsonl")):
        if time.strftime("%Y-%m", time.gmtime(mtime(path))) != month:
            continue
        for e in reversed(tail(path)):
            n = (e.get("data") or {}).get("totalPremiumRequests")
            if n is not None:
                total, seen = total + n, True
                break
    return meter("copilot", count=int(round(total))) if seen else None

def usage(open_sessions, now=None):
    """One entry for every tool with a figure or an open session."""
    now = now or time.time()
    found = {}
    for source in (claude_usage, codex_usage, copilot_usage):
        try:
            if m := source(now):
                found[m["t"]] = m
        except Exception as e:
            print(f"{source.__name__}: {type(e).__name__}: {e}", flush=True)
    for s in open_sessions:
        found.setdefault(s["tool"], meter(s["tool"]))
    return list(found.values())

if __name__ == "__main__":
    found = sessions()
    for s in found:
        print(s)
    for m in usage(found):
        print(m)
