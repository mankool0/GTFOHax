#!/usr/bin/env python3
"""Run a GTFO host and client side by side on this PC, without Steam or internet. See README.md."""
import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

if os.name == "nt":
    import system_windows as platform
else:
    import system_linux as platform

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent

APPID = "493520"
COMPANY = "10 Chambers Collective"  # Unity names the folders for saves, logs and crash reports after this
EMU_URL = ("https://github.com/Detanup01/gbe_fork/releases/download/"
           "release-2026_09_27/emu-win-release-vs22.7z")
EMU_SHA256 = "300186c34f49a9ea75b33ce2af299267cc1dad0225cf45e81a229578d4e11c85"

ROLES = ("host", "client")
# Made up. Steam numbers accounts upwards from 0 and these are near the end of the range, so that they don't
# belong to a real person. The first number is what every normal account's id starts from.
STEAM_IDS = {"host": 76561197960265728 + 0xFFFFFF01, "client": 76561197960265728 + 0xFFFFFF02}
HARNESS = REPO / "build/devtest/gtfo_dev_harness.dll"


def die(msg):
    sys.exit(f"error: {msg}")


def env_path(name):
    return Path(os.environ[name]).expanduser().absolute() if os.environ.get(name) else None


def steam_libraries(steam):
    """Every folder Steam installs games to."""
    try:
        text = (steam / "steamapps/libraryfolders.vdf").read_text(encoding="utf-8")
    except OSError:
        text = ""
    found = [Path(p.replace("\\\\", "\\")) for p in re.findall(r'"path"\s+"([^"]+)"', text)]
    return [steam, *(p for p in found if p != steam)]


def find_game(libraries):
    games = [lib / "steamapps/common/GTFO" for lib in libraries]
    return next((g for g in games if (g / "GTFO.exe").exists()), games[0])


STEAM = env_path("STEAM_DIR") or next((d for d in platform.steam_dirs() if (d / "steamapps").is_dir()),
                                      platform.steam_dirs()[0])
LIBRARIES = steam_libraries(STEAM)
GAME = env_path("GTFO_DIR") or find_game(LIBRARIES)
DATA = env_path("GTFODEV_HOME") or platform.DATA
RUN = DATA / "run"  # files exchanged with the harness DLL
MOD = next((REPO / m for m in platform.MODS if (REPO / m).exists()), REPO / platform.MODS[0])
system = platform.System(DATA, STEAM, LIBRARIES, GAME.parent.parent, APPID)


def game_dir(role):
    return DATA / f"game-{role}"


def company(role):
    """What this role's copy of the game has instead of COMPANY. It must be just as long."""
    name = f"gtfodev-{role}-"
    return name + hashlib.sha256(str(DATA).encode()).hexdigest()[:len(COMPANY) - len(name)]


def saves_dir(role):
    return system.appdata(role) / "LocalLow" / company(role) / "GTFO"


def fetch_emulator():
    out = DATA / "emulator"
    if (out / "release").is_dir():
        return out / "release"
    archive = DATA / "emulator.7z"
    if not archive.exists():
        print("downloading the Steam emulator (gbe_fork)")
        with urllib.request.urlopen(EMU_URL, timeout=30) as r, open(archive, "wb") as f:
            shutil.copyfileobj(r, f)
    if hashlib.sha256(archive.read_bytes()).hexdigest() != EMU_SHA256:
        die(f"{archive} does not match the expected checksum, delete it and retry")
    out.mkdir(exist_ok=True)
    unpacker = next((u for u in map(shutil.which, platform.UNPACKERS) if u), None)
    if not unpacker:
        die("need 7-Zip to unpack the emulator")
    options = ["-xf", archive, "-C", out] if "tar" in Path(unpacker).stem else ["x", "-y", f"-o{out}", archive]
    subprocess.run([unpacker, *options], check=True, stdout=subprocess.DEVNULL)
    return out / "release"


def build_harness():
    build = REPO / "build/devtest"
    build.mkdir(parents=True, exist_ok=True)
    with open(build / "lock", "w") as lock:
        platform.lock(lock)  # two setups with different GTFODEV_HOME share the build
        run_build(build)


def run_build(build):
    if not (build / "CMakeCache.txt").exists():
        subprocess.run([platform.cmake(), "-S", HERE, "-B", build], check=True, stdout=subprocess.DEVNULL)
    r = subprocess.run([platform.cmake(), "--build", build, "--config", "Release", "--parallel"],
                       capture_output=True, text=True)
    if r.returncode:
        die("harness build failed:\n" + r.stdout[-2000:] + r.stderr[-4000:])


def setup_game(role):
    dst = game_dir(role)
    if not dst.exists():
        print(f"copying the game for the {role} (15 GB, or no extra space on btrfs and xfs)")
        tmp = dst.with_suffix(".tmp")
        shutil.rmtree(tmp, ignore_errors=True)  # from a copy that was interrupted
        platform.copy_tree(GAME, tmp)
        tmp.rename(dst)

    # Unity refuses to start a second copy while this line is there
    boot = dst / "GTFO_Data/boot.config"
    lines = [l for l in boot.read_text().splitlines() if not l.startswith("single-instance")]
    boot.write_text("\n".join(lines) + "\n")
    rename_company(dst / "GTFO_Data", company(role))

    plugins = dst / "GTFO_Data/Plugins/x86_64"
    original = GAME / "GTFO_Data/Plugins/x86_64/steam_api64.dll"
    # The experimental build is the one that supports load_dlls
    shutil.copy(fetch_emulator() / "experimental/x64/steam_api64.dll", plugins)
    cfg = plugins / "steam_settings"
    (cfg / "load_dlls").mkdir(parents=True, exist_ok=True)
    shutil.copy(HARNESS, cfg / "load_dlls")
    (cfg / "steam_appid.txt").write_text(APPID)
    names = re.findall(rb"\0((?:Steam[A-Za-z]+\d{3}|STEAM[A-Z_]+_INTERFACE_VERSION_?\d+))(?=\0)",
                       original.read_bytes())
    (cfg / "steam_interfaces.txt").write_text(
        "\n".join(sorted({n.decode() for n in names})) + "\n")
    (cfg / "configs.user.ini").write_text(
        f"[user::general]\naccount_name=Dev{role.capitalize()}\n"
        f"account_steamid={STEAM_IDS[role]}\nlanguage=english\n"
        "[user::saves]\nlocal_save_path=./emulator_saves\n")
    (cfg / "configs.main.ini").write_text("[main::connectivity]\nlisten_port=47584\n")
    (cfg / "configs.overlay.ini").write_text("[overlay::general]\nenable_experimental_overlay=0\n")
    (cfg / "custom_broadcasts.txt").write_text("127.0.0.1\n10.99.0.1\n")


def rename_company(data, name):
    """Gives a copy of the game its own save folder. On Windows it would share the real game's otherwise."""
    info = data / "app.info"
    old = info.read_bytes().splitlines()[0]
    if old == name.encode():
        return
    for file in (data / "globalgamemanagers", info):  # info last, it tells whether we got this far
        content = file.read_bytes()
        if content.count(old) != 1 or len(old) != len(name):
            die(f"can't change the save folder in {file}")
        file.write_bytes(content.replace(old, name.encode()))


def setup_settings(role, size, sound):
    saves = saves_dir(role)
    saves.mkdir(parents=True, exist_ok=True)
    settings = saves / "GTFO_Settings.txt"
    real = system.real_appdata() / "LocalLow" / COMPANY / "GTFO/GTFO_Settings.txt"
    if not settings.exists() and real.exists():
        shutil.copy(real, settings)
    if settings.exists():
        data = json.loads(settings.read_text(encoding="utf-8-sig"))
        w, h = size
        data["Video"]["Resolution"]["Value"].update(x=float(w), y=float(h))
        data["Video"]["FullScreen"]["Value"] = 3  # UnityEngine.FullScreenMode.Windowed
        # Not by taking the sound device away: the game's sound engine crashes without one
        data["Audio"]["MasterVolume"]["Value"] = 1.0 if sound else 0.0
        settings.write_text(json.dumps(data, indent=2), encoding="utf-8")


def setup(size, sound=False, headless=False):
    if not (GAME / "GTFO.exe").exists():
        die(f"no game at {GAME} (set GTFO_DIR)")
    if problem := system.check(headless):
        die(problem)
    DATA.mkdir(parents=True, exist_ok=True)
    RUN.mkdir(exist_ok=True)
    build_harness()
    for role in ROLES:
        setup_game(role)
        system.prepare(role)
        setup_settings(role, size, sound)


def launch(role, size, level, args):
    env = {"GTFODEV_DIR": system.game_path(RUN), "GTFODEV_ROLE": role}
    if level:
        env.update(GTFODEV_RUNDOWN=str(level["rundown"]), GTFODEV_TIER=str(level["tier"]),
                   GTFODEV_INDEX=str(level["index"]))
        env["GTFODEV_AUTOSTART"] = "0" if args.lobby_only or args.menu else "1"
        env["GTFODEV_MENU"] = "1" if args.menu else "0"
        env["GTFODEV_PLAYERS"] = "1" if args.solo else "2"
        env["GTFODEV_GOD"] = "1" if args.god else "0"
        env["GTFODEV_WAITS"] = "1" if args.waits else "0"
        env["GTFODEV_SEED"] = str(args.seed)
        if role in args.modded:
            env["GTFODEV_MOD"] = system.game_path(args.dll)
            (game_dir(role) / "GTFOHax.log").unlink(missing_ok=True)
    with open(DATA / f"launch-{role}.log", "w") as log:
        cmd = [game_dir(role) / "GTFO.exe", "-screen-fullscreen", "0", "-screen-width", str(size[0]),
               "-screen-height", str(size[1])]
        if args.d3d12:
            cmd.append("-force-d3d12")
        system.start(role, cmd, env, log, args.headless, size)


class Events:
    """Follows the harness event files and prints new lines as they arrive."""

    def __init__(self, roles):
        self.seen = {r: 0 for r in roles}
        self.lines = {r: [] for r in roles}

    def poll(self):
        for role, n in self.seen.items():
            f = RUN / f"{role}.events"
            text = f.read_text() if f.exists() else ""
            new = text[n:text.rfind("\n") + 1]
            self.seen[role] += len(new)
            for line in new.splitlines():
                print(f"{role:>6} {line}", flush=True)
                self.lines[role].append(line.split(maxsplit=1)[1])

    def wait(self, wanted, timeout):
        """wanted: {role: event text}. Returns None, or what went wrong."""
        deadline = time.time() + timeout
        started = time.time()
        while time.time() < deadline:
            self.poll()
            if all(w in self.lines[r] for r, w in wanted.items()):
                return None
            for role in wanted:
                if time.time() - started > 20 and not system.running(role):
                    self.poll()
                    return f"{role} is no longer running"
            time.sleep(0.5)
        missing = [f"{r}: {w}" for r, w in wanted.items() if w not in self.lines[r]]
        return f"timed out after {timeout}s waiting for " + ", ".join(missing)


def responding(role):
    f = RUN / f"{role}.alive"
    return system.running(role) and f.exists() and time.time() - f.stat().st_mtime < 5


def crash_reports(role):
    """error.log files Unity wrote for this role, oldest first."""
    crashes = system.appdata(role) / "Local/Temp" / company(role) / "GTFO/Crashes"
    return sorted(crashes.glob("*/error.log"), key=lambda f: f.stat().st_mtime)


def clear_run_files():
    for f in RUN.iterdir():
        if f.suffix in (".events", ".cmd", ".alive") or f.name == "lobby":
            f.unlink()


def read_levels():
    f = RUN / "levels.tsv"
    if not f.exists():
        die("no level list yet, run: devtest.py levels --refresh")
    levels = []
    for line in f.read_text(encoding="utf-8").splitlines():
        rundown, block, tier, index, enabled, prefix, name = line.split("\t")
        levels.append(dict(rundown=int(rundown), block=block, tier=int(tier), index=int(index),
                           enabled=enabled == "1", prefix=prefix, name=name))
    return levels


def level_code(level):
    # "Rundown 7.0" and "ALT Rundown 1.0" are what the menu shows as R7 and R1
    m = re.fullmatch(r"(?:ALT )?Rundown (\d)\.0", level["block"])
    rundown = f"R{m[1]}" if m else f"{level['rundown']}:"
    return f"{rundown}{'ABCDE'[level['tier'] - 1]}{level['index'] + 1}"


def find_level(text):
    levels = read_levels()
    for level in levels:
        if text.upper() == level_code(level):
            return level
    die(f"no level {text!r}, see: devtest.py levels")


def parse_size(text):
    w, h = text.lower().split("x")
    return int(w), int(h)


def cmd_setup(args):
    setup(args.size)
    print(f"ready: {DATA}")


def cmd_levels(args):
    if args.refresh or not (RUN / "levels.tsv").exists():
        if any(system.running(r) for r in ROLES):
            die("a dev game is running, stop it first")
        setup(args.size)
        clear_run_files()
        args.headless = args.d3d12 = False
        launch("host", args.size, None, args)
        problem = Events(["host"]).wait({"host": "menu ready"}, 180)
        cmd_stop(args)
        if problem:
            die(problem)
    for level in read_levels():
        print(f"{level_code(level):8} {level['name']:32} {level['block']}"
              + ("" if level["enabled"] else "  (disabled)"))


def send(role, command):
    tmp = RUN / f"{role}.cmd.tmp"
    tmp.write_text(command)
    tmp.replace(RUN / f"{role}.cmd")


# When --host-exit and --client-exit happen: game state, default --after and default --watch. While
# generating, the client only reacts to losing the host once the level is done.
PHASES = {"generating": ("state Generating", 3, 90), "elevator": ("state StopElevatorRide", 0, 30),
          "level": ("state InLevel", 10, 30), "fail": ("state ExpeditionFail", 3, 30)}


def modded_roles(args):
    if args.solo:
        return [] if args.mod == "none" else ["host"]
    return {"none": [], "both": list(ROLES)}.get(args.mod, [args.mod])


def cmd_run(args):
    level = find_level(args.level)
    args.dll = args.dll.expanduser().resolve()
    args.modded = modded_roles(args)
    if args.modded and not args.dll.exists():
        die(f"{args.dll} not found, build the mod first")
    if (args.host_exit or args.client_exit) and (args.solo or args.lobby_only or args.menu):
        die("--host-exit and --client-exit need both games in the level")
    if any(system.running(r) for r in ROLES):
        die("a dev game is already running, use: devtest.py stop")
    setup(args.size, args.sound, args.headless)
    clear_run_files()
    roles = ROLES[:1] if args.solo else ROLES
    print(f"{level_code(level)} {level['name']}, mod on: {' and '.join(args.modded) or 'nobody'}")
    started = time.time()
    for role in roles:
        launch(role, args.size, level, args)
    events = Events(roles)
    exiting = args.host_exit or args.client_exit
    goal, delay, _ = PHASES[args.at if exiting and args.at != "fail" else "level"]
    if args.watch is None:
        args.watch = PHASES[args.at][2]
    if args.lobby_only:
        goal = "state Lobby"
    if args.menu:
        goal = "menu ready"
    problem = events.wait({r: goal for r in roles}, args.timeout)
    if problem:
        die(f"{problem}\nThe games were left as they are; see: devtest.py logs")
    for role in args.modded:
        check_mod_loaded(role)
    if not exiting and not args.recalls and not args.wipes:
        print("ready")
        return

    # Judge the games with the mod. Without any, judge the one left behind.
    subjects = args.modded or (["host"] if args.solo or args.client_exit else ["client"])
    if exiting and args.at == "fail":
        time.sleep(5)
        send("host", "fail")
        goal, delay, _ = PHASES["fail"]
        problem = events.wait({r: goal for r in roles}, 30)
        if problem:
            die(problem)
    time.sleep(delay if args.after is None else args.after)
    if args.recalls:
        run_recalls(events, subjects, args.recalls)
    if args.wipes:
        run_wipes(events, roles, subjects, args.wipes)
    if args.host_exit:
        run_exit(events, "host", args.host_exit, goal, subjects, args.watch, started)
    if args.client_exit:
        run_exit(events, "client", args.client_exit, goal, subjects, args.watch, started)
    print(f"PASS: {' and '.join(subjects)}")


def check_mod_loaded(role):
    """A mod that failed to load or hook would pass every test."""
    log = game_dir(role) / "GTFOHax.log"
    deadline = time.time() + 30
    while time.time() < deadline:
        text = log.read_text(errors="replace") if log.exists() else ""
        if "Failed Initializing Hooks" in text:
            sys.exit(f"FAIL: the mod could not install its hooks on the {role}, see {log}")
        if "Initialized Hooks" in text:
            return
        time.sleep(0.5)
    sys.exit(f"FAIL: the mod did not load on the {role}")


def run_recalls(events, subjects, count):
    send("host", f"recall {count}")
    watch(events, subjects, count * 3 + 20, until=("host", "recalls done", 1))
    watch(events, subjects, 5)


def run_wipes(events, roles, subjects, count):
    for role in roles:
        send(role, "checkpoint")
    watch(events, subjects, 5)
    for n in range(1, count + 1):
        send("host", "fail")
        for role in roles:
            watch(events, subjects, 30, until=(role, "state ExpeditionFail", n))
        watch(events, subjects, 3)
        send("host", "reload")
        for role in roles:
            watch(events, subjects, 30, until=(role, "state InLevel", n + 1))
        watch(events, subjects, 5)


def run_exit(events, leaver, how, goal, subjects, seconds, started):
    other = "client" if leaver == "host" else "host"
    mark = {role: len(lines) for role, lines in events.lines.items()}
    print(f"{leaver} exit: {how}, watching for {seconds:.0f}s")
    # Eject is the client dropping out by itself, the host stays
    gone = how != "eject" and how != "leave"
    alive = [r for r in subjects if r != leaver or not gone]
    if how in ("kill", "freeze"):
        system.kill(leaver) if how == "kill" else system.freeze(leaver)
        watch(events, alive, 10)
        send(other, "hosttimeout")
    elif how == "eject":
        send("client", "eject")
        # This aborts the level but waits for the host; leaving is what destroys it
        watch(events, alive, 3)
        send("client", "leave")
    else:
        send(leaver, how)
    watch(events, alive, seconds)

    if how == "freeze":
        system.kill(leaver)
    if leaver in subjects and how in ("quit", "close"):
        if system.running(leaver):
            sys.exit(f"FAIL: {leaver} is still running {seconds:.0f}s after it was closed")
        fail_on_crash_report(leaver, started)
    # Without this the client never dealt with losing the host, so surviving proves nothing
    if leaver == "host" and not host_loss_seen(events.lines["client"][mark["client"]:], how, goal):
        sys.exit("INCONCLUSIVE: the client never noticed the host leaving")
    if how == "leave" and "state NoLobby" not in events.lines[leaver][mark[leaver]:]:
        sys.exit(f"INCONCLUSIVE: the {leaver} did not get back to the menu")


def host_loss_seen(after, how, goal):
    if how == "eject":
        return "state NoLobby" in after
    return "master DevClient" in after or any(l.startswith("state ") and l != goal for l in after)


def fail_on_crash_report(role, since):
    reports = [f for f in crash_reports(role) if f.stat().st_mtime > since]
    if reports:
        sys.exit(f"FAIL: {role} crashed" + "".join(f"\ncrash report: {f}" for f in reports))


def watch(events, roles, seconds, until=None):
    """Exits with FAIL if one of the games dies or hangs within the given time. With until (role, event,
    count), returns once the event was seen that often, and gives up if it was not."""
    start = time.time()
    while time.time() - start < seconds:
        events.poll()
        for role in roles:
            if not responding(role):
                state = "hung or crashed" if system.running(role) else "gone"
                time.sleep(5)  # let Unity finish writing its crash report
                fail_on_crash_report(role, start)
                sys.exit(f"FAIL: {role} {state} after {time.time() - start:.0f}s")
        if until and events.lines[until[0]].count(until[1]) >= until[2]:
            return
        time.sleep(0.5)
    if until:
        sys.exit(f"INCONCLUSIVE: {until[0]} never got to: {until[1]}")


def cmd_send(args):
    if not system.running(args.role):
        die(f"the {args.role} is not running")
    events = Events([args.role])
    events.seen[args.role] = len((RUN / f"{args.role}.events").read_text())
    send(args.role, " ".join([args.command, *args.arguments]))
    time.sleep(1)
    events.poll()


def cmd_kill(args):
    print(f"killed {system.kill(args.role)} processes of the {args.role}")


def cmd_freeze(args):
    print(f"froze {system.freeze(args.role)} processes of the {args.role}")


def cmd_unfreeze(args):
    print(f"resumed {system.unfreeze(args.role)} processes of the {args.role}")


def cmd_screenshot(args):
    out = args.file.expanduser().resolve()
    out.unlink(missing_ok=True)
    if not system.screenshot(args.role, out):
        die(f"the {args.role} is not running with --headless")
    for _ in range(20):
        if out.exists():
            return print(out)
        time.sleep(0.25)
    die("gamescope took no screenshot")


def cmd_status(args):
    for role in ROLES:
        f = RUN / f"{role}.events"
        last = f.read_text().splitlines()[-1:] if f.exists() else []
        print(f"{role:>6} {'running' if system.running(role) else 'not running':12}"
              f" last event: {last[0].strip() if last else '-'}")


def cmd_logs(args):
    for role in ROLES:
        print(f"{role}:")
        for f in (RUN / f"{role}.events", saves_dir(role) / "Player.log",
                  game_dir(role) / "GTFOHax.log", DATA / f"launch-{role}.log"):
            if f.exists():
                print(f"  {f}")
        for f in crash_reports(role)[-3:]:
            print(f"  {f}")


def cmd_stop(args):
    for role in ROLES:
        system.kill(role)
    system.cleanup()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--size", type=parse_size, default="1280x720", help="window size, WxH")
    sub = p.add_subparsers(dest="cmd", required=True)

    def command(name, func, help):
        s = sub.add_parser(name, help=help)
        s.set_defaults(func=func)
        return s

    command("setup", cmd_setup, "create or refresh the dev copies (run does this too)")
    s = command("levels", cmd_levels, "list levels")
    s.add_argument("--refresh", action="store_true", help="read them from the game again")
    s = command("run", cmd_run, "start host and client and drop both into a level")
    s.add_argument("level", help="level code from the levels command")
    s.add_argument("--mod", choices=("client", "host", "both", "none"), default="client",
                   help="which games load the mod (default: client; with --solo, anything but none "
                        "means the host)")
    s.add_argument("--dll", type=Path, default=MOD, help="mod build to load (default: the one you built)")
    s.add_argument("--lobby-only", action="store_true", help="stop once both are in the lobby")
    s.add_argument("--menu", action="store_true",
                   help="stop in the menu, with the level's rundown to be opened by hand")
    s.add_argument("--solo", action="store_true", help="host only")
    s.add_argument("--god", action="store_true", help="players can't die")
    s.add_argument("--seed", type=int, default=0, metavar="N",
                   help="build the same level every time, except for the enemies (default: random)")
    s.add_argument("--waits", action="store_true",
                   help="keep the intro and the elevator ride, and pick the rundown in the menu, like a player")
    s.add_argument("--headless", action="store_true",
                   help="run the games without a window (Linux with gamescope)")
    s.add_argument("--d3d12", action="store_true", help="run the games in Direct3D 12 instead of 11")
    s.add_argument("--sound", action="store_true", help="play the games' sound (default: silent)")
    s.add_argument("--host-exit", choices=("quit", "close", "leave", "kill", "freeze", "eject"),
                   help="end the host this way and check the games with the mod")
    s.add_argument("--client-exit", choices=("quit", "close", "leave"),
                   help="end the client this way and check the games with the mod")
    s.add_argument("--at", choices=PHASES, default="level",
                   help="when to do --host-exit or --client-exit (default: level); "
                        "fail is the screen after a team wipe")
    s.add_argument("--wipes", type=int, default=0, metavar="N",
                   help="N times: fail the expedition and reload the checkpoint (works with --solo)")
    s.add_argument("--recalls", type=int, default=0, metavar="N",
                   help="restore the level in place N times, as happens when a client takes over "
                        "from a host that left (works with --solo)")
    s.add_argument("--after", type=float, help="seconds to wait before the test (default: depends on --at)")
    s.add_argument("--watch", type=float, help="seconds to watch the games after an exit (default: depends on --at)")
    s.add_argument("--timeout", type=int, default=300)
    s = command("send", cmd_send, "send a command to a running game")
    s.add_argument("role", choices=ROLES)
    s.add_argument("command", choices=("leave", "quit", "close", "eject", "hosttimeout", "start", "fail", "win", "back",
                                        "checkpoint", "reload", "mod", "key", "resize", "frametimes", "scout",
                                        "look", "spawn", "gear", "wield", "fire", "mouse", "marker", "offsets",
                                        "poke", "info", "hurt", "infect", "trace", "chat", "terminal", "hold", "record",
                                        "probe", "gears", "load", "item", "warp", "lookat", "find", "enemies", "drift", "killall",
                                        "types", "shake", "melee", "drama", "tap", "interactions", "watch", "puzzle", "scans", "door", "hack",
                                        "realterminal", "terminals", "type", "screen", "reactor", "page", "settingsfield", "keydown", "keyup",
                                        "levels", "rundown", "level", "popup"),
                   help="leave: exit to menu; quit: close the game normally; close: like Alt+F4; "
                        "fail, win: end the expedition; back: to the lobby after it; checkpoint: store one (send it to both games); reload: go back to it; "
                        "eject: drop out of the level as if the host was lost for good; "
                        "hosttimeout: tell the client its connection to the host timed out; "
                        "start: start the level; mod: load the mod now; "
                        "key CODE: press a key, given as a Windows virtual key code; "
                        "resize WIDTH HEIGHT: resize the window; "
                        "frametimes SECONDS: measure frame times without a frame rate cap; "
                        "chat on|off: open or close the chat; terminal on|off: as if at a terminal; "
                        "the rest are for testing combat and features, see the README")
    s.add_argument("arguments", nargs="*")
    for name, func, text in (("kill", cmd_kill, "end a game abruptly, like a crash"),
                             ("freeze", cmd_freeze, "suspend a game, like a lost connection"),
                             ("unfreeze", cmd_unfreeze, "resume a frozen game")):
        command(name, func, text).add_argument("role", choices=ROLES)
    s = command("screenshot", cmd_screenshot, "take a picture of a --headless game")
    s.add_argument("role", choices=ROLES)
    s.add_argument("file", type=Path)
    command("status", cmd_status, "show what is running")
    command("logs", cmd_logs, "print log file locations")
    command("stop", cmd_stop, "close both dev games and the sandbox")

    args = p.parse_args()
    args.func(args)


if __name__ == "__main__":
    main()
