"""Linux side of devtest.py: each game runs through Proton in its own prefix, without internet."""
import fcntl
import os
import shutil
import signal
import subprocess
import sys
from pathlib import Path

NET_SETUP = """set -e
ip link set lo up
ip link add dummy0 type dummy
ip addr add 10.99.0.1/24 broadcast 10.99.0.255 dev dummy0
ip link set dummy0 up
ip route add default dev dummy0
echo ready
exec sleep infinity"""

DATA = Path(os.environ.get("XDG_DATA_HOME") or "~/.local/share").expanduser() / "gtfohax-dev"
MODS = ("build/GTFOHax.dll",)
UNPACKERS = ("7z", "7zz", "7za", "bsdtar")
APPDATA = "pfx/drive_c/users/steamuser/AppData"


def steam_dirs():
    return [Path(p).expanduser() for p in (
        "~/.local/share/Steam", "~/.steam/steam", "~/.steam/debian-installation",
        "~/.var/app/com.valvesoftware.Steam/.local/share/Steam", "~/snap/steam/common/.local/share/Steam")]


def cmake():
    return "cmake"


def lock(file):
    fcntl.flock(file, fcntl.LOCK_EX)


def copy_tree(src, dst):
    subprocess.run(["cp", "-a", "--reflink=auto", src, dst], check=True)


def find_proton(steam, libraries):
    """The version this was tested with, or else the newest one."""
    found = [p.parent for lib in libraries for p in lib.glob("steamapps/common/Proton*/proton")]
    found += [p.parent for p in steam.glob("compatibilitytools.d/*/proton")]

    def rank(path):
        number = path.name.removeprefix("Proton ").split()[0]
        return path.name.startswith("Proton 9.0"), float(number) if number.replace(".", "", 1).isdigit() else 0
    return max(found, key=rank, default=None)


class System:
    def __init__(self, data, steam, libraries, steamapps, appid):
        self.data, self.steam, self.appid = data, steam, appid
        self.compatdata = steamapps / "compatdata" / appid
        self.proton = Path(os.environ["PROTON_DIR"]).expanduser() if "PROTON_DIR" in os.environ \
            else find_proton(steam, libraries)

    def check(self, headless=False):
        """What is missing to run the games, or None."""
        if not self.proton or not (self.proton / "proton").exists():
            return "Proton not found, install it in Steam or set PROTON_DIR"
        for tool in ("unshare", "nsenter", "ip"):
            if not shutil.which(tool):
                return f"{tool} not found, install util-linux and iproute2"
        if headless and not shutil.which("gamescope"):
            return "--headless needs gamescope"
        return None

    def game_path(self, path):
        """The path as the game sees it."""
        return "Z:" + str(path)

    def appdata(self, role):
        return self.prefix(role) / APPDATA

    def real_appdata(self):
        return self.compatdata / APPDATA

    def prepare(self, role):
        prefix = self.prefix(role)
        if (prefix / "pfx/system.reg").exists():
            return
        print(f"creating the Proton prefix for the {role}")
        prefix.mkdir(exist_ok=True)
        # Not "proton run": that starts Proton's steam.exe, which would talk to the real Steam
        r = subprocess.run(self.sandboxed([self.proton / "proton", "getcompatpath", "/"]),
                           env=self.env(role), capture_output=True, text=True)
        if not (prefix / "pfx/system.reg").exists():
            sys.exit("error: prefix creation failed:\n" + r.stderr[-3000:])

    def start(self, role, cmd, env, log, headless, size):
        cmd = self.sandboxed([self.proton / "proton", "runinprefix", *cmd])
        if headless:
            cmd = ["gamescope", "--backend", "headless", "-W", str(size[0]), "-H", str(size[1]), "--", *cmd]
        subprocess.Popen(cmd, env=self.env(role) | env, cwd=self.data / f"game-{role}",
                         stdin=subprocess.DEVNULL, stdout=log, stderr=log, start_new_session=True)

    def running(self, role):
        for pid in self.pids(role):
            try:
                if b"GTFO.exe" in Path(f"/proc/{pid}/cmdline").read_bytes():
                    return True
            except OSError:
                pass
        return False

    def kill(self, role):
        self.signal(role, signal.SIGCONT)
        return self.signal(role, signal.SIGKILL)

    def freeze(self, role):
        return self.signal(role, signal.SIGSTOP)

    def unfreeze(self, role):
        return self.signal(role, signal.SIGCONT)

    def screenshot(self, role, out):
        """Whether the game runs headless, so that a picture could be requested."""
        for pid in self.pids(role):
            env = dict(e.partition(b"=")[::2] for e in Path(f"/proc/{pid}/environ").read_bytes().split(b"\0"))
            if display := env.get(b"GAMESCOPE_WAYLAND_DISPLAY"):
                subprocess.run(["gamescopectl", "screenshot", out], stdout=subprocess.DEVNULL,
                               env=dict(os.environ, GAMESCOPE_WAYLAND_DISPLAY=display.decode()))
                return True
        return False

    def cleanup(self):
        if pid := self.netns_pid():
            os.kill(pid, signal.SIGTERM)
        (self.data / "netns.pid").unlink(missing_ok=True)

    # The rest is only used in this file

    def prefix(self, role):
        return self.data / f"prefix-{role}"

    def env(self, role):
        # "runinprefix" leaves these out, and the game would get Wine's own Direct3D instead of DXVK and vkd3d-proton
        overrides = "d3d9,d3d10core,d3d11,dxgi,d3d12,d3d12core=n"
        if own := os.environ.get("WINEDLLOVERRIDES"):
            overrides += ";" + own
        return dict(os.environ, WINEDLLOVERRIDES=overrides, STEAM_COMPAT_DATA_PATH=str(self.prefix(role)),
                    STEAM_COMPAT_CLIENT_INSTALL_PATH=str(self.steam),
                    SteamAppId=self.appid, SteamGameId=self.appid, WINEDEBUG="-all")

    def pids(self, role):
        """Every process running in this role's dev prefix. Matching on the prefix path in the
        environment means the real game and the real Steam can never be picked up."""
        needle = f"WINEPREFIX={self.prefix(role)}/pfx".encode()
        pids = []
        for p in Path("/proc").iterdir():
            if not p.name.isdigit():
                continue
            try:
                if any(e.rstrip(b"/") == needle for e in (p / "environ").read_bytes().split(b"\0")):
                    pids.append(int(p.name))
            except OSError:
                pass
        return pids

    def signal(self, role, sig):
        pids = self.pids(role)
        for pid in pids:
            try:
                os.kill(pid, sig)
            except ProcessLookupError:
                pass
        return len(pids)

    def netns_pid(self):
        """Pid of the process holding the network sandbox open, or None."""
        try:
            pid = int((self.data / "netns.pid").read_text())
            if Path(f"/proc/{pid}/cmdline").read_bytes() == b"sleep\0infinity\0":
                return pid
        except (OSError, ValueError):
            pass
        return None

    def ensure_netns(self):
        if pid := self.netns_pid():
            return pid
        p = subprocess.Popen(["unshare", "-rn", "sh", "-c", NET_SETUP], stdout=subprocess.PIPE,
                             stdin=subprocess.DEVNULL, start_new_session=True, text=True)
        if p.stdout.readline().strip() != "ready":
            sys.exit("error: could not create the network sandbox. Some distributions, such as Ubuntu, don't "
                     "let normal programs create user namespaces, see: sysctl kernel.apparmor_restrict_unprivileged_userns")
        (self.data / "netns.pid").write_text(str(p.pid))
        return p.pid

    def sandboxed(self, cmd):
        """Wrap a command to run inside the sandbox, as our own user."""
        return ["nsenter", "-t", str(self.ensure_netns()), "-U", "-n", "--preserve-credentials",
                "unshare", "-U", f"--map-user={os.getuid()}", f"--map-group={os.getgid()}", "--", *cmd]
