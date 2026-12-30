"""Windows side of devtest.py: the games run directly. Nothing but their folder and their saves is separate
from the real game, and the Steam emulator is what keeps them off the internet."""
import ctypes
import msvcrt
import os
import shutil
import signal
import subprocess
import time
import winreg
from ctypes import wintypes
from pathlib import Path

# Not in AppData, where the Python from the Microsoft Store sees different files than the game does
DATA = Path.home() / "gtfohax-dev"
MODS = ("x64/Debug/GTFOHax.dll", "x64/Release/GTFOHax.dll", "build/GTFOHax.dll")
UNPACKERS = ("7z", r"C:\Program Files\7-Zip\7z.exe", r"C:\Windows\System32\tar.exe")

PROCESS_SUSPEND_RESUME = 0x0800
PROCESS_QUERY_LIMITED_INFORMATION = 0x1000

kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
kernel32.OpenProcess.argtypes = (wintypes.DWORD, wintypes.BOOL, wintypes.DWORD)
kernel32.OpenProcess.restype = wintypes.HANDLE
kernel32.CloseHandle.argtypes = (wintypes.HANDLE,)
kernel32.QueryFullProcessImageNameW.argtypes = (
    wintypes.HANDLE, wintypes.DWORD, wintypes.LPWSTR, ctypes.POINTER(wintypes.DWORD))
kernel32.K32EnumProcesses.argtypes = (
    ctypes.POINTER(wintypes.DWORD), wintypes.DWORD, ctypes.POINTER(wintypes.DWORD))
ntdll = ctypes.WinDLL("ntdll")
ntdll.NtSuspendProcess.argtypes = ntdll.NtResumeProcess.argtypes = (wintypes.HANDLE,)


def steam_dirs():
    dirs = []
    for root, key, value in ((winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam", "SteamPath"),
                             (winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\WOW6432Node\Valve\Steam", "InstallPath")):
        try:
            with winreg.OpenKey(root, key) as k:
                dirs.append(Path(winreg.QueryValueEx(k, value)[0]))
        except OSError:
            pass
    return dirs + [Path(r"C:\Program Files (x86)\Steam")]


def cmake():
    if shutil.which("cmake"):
        return "cmake"
    # Visual Studio has its own, which is only on the PATH in its developer prompt
    vswhere = Path(os.environ.get("ProgramFiles(x86)", "")) / "Microsoft Visual Studio/Installer/vswhere.exe"
    if vswhere.exists():
        out = subprocess.run([vswhere, "-latest", "-products", "*", "-find", r"Common7\IDE\**\CMake\bin\cmake.exe"],
                             capture_output=True, text=True).stdout.splitlines()
        if out:
            return out[0]
    return "cmake"


def lock(file):
    while True:
        try:
            return msvcrt.locking(file.fileno(), msvcrt.LK_NBLCK, 1)
        except OSError:
            time.sleep(0.5)


def copy_tree(src, dst):
    shutil.copytree(src, dst)


def image_path(pid):
    """Full path of the program a process runs, or None."""
    handle = kernel32.OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, False, pid)
    if not handle:
        return None
    buffer = ctypes.create_unicode_buffer(32768)
    size = wintypes.DWORD(len(buffer))
    ok = kernel32.QueryFullProcessImageNameW(handle, 0, buffer, ctypes.byref(size))
    kernel32.CloseHandle(handle)
    return Path(buffer.value) if ok else None


class System:
    def __init__(self, data, steam, libraries, steamapps, appid):
        self.data, self.appid = data, appid

    def check(self, headless=False):
        """What is missing to run the games, or None."""
        return "--headless only works on Linux" if headless else None

    def game_path(self, path):
        """The path as the game sees it."""
        return str(path)

    def appdata(self, role):
        return self.real_appdata()

    def real_appdata(self):
        return Path(os.environ["LOCALAPPDATA"]).parent

    def prepare(self, role):
        pass

    def start(self, role, cmd, env, log, headless, size):
        subprocess.Popen(cmd, env=dict(os.environ, SteamAppId=self.appid, SteamGameId=self.appid) | env,
                         cwd=self.data / f"game-{role}", stdin=subprocess.DEVNULL, stdout=log, stderr=log,
                         creationflags=subprocess.DETACHED_PROCESS | subprocess.CREATE_NEW_PROCESS_GROUP)

    def running(self, role):
        return any(path.name.lower() == "gtfo.exe" for _, path in self.processes(role))

    def kill(self, role):
        processes = self.processes(role)
        for pid, _ in processes:
            try:
                os.kill(pid, signal.SIGTERM)  # ends it at once, Windows has no polite variant of this
            except OSError:
                pass
        return len(processes)

    def freeze(self, role):
        return self.each_handle(role, ntdll.NtSuspendProcess)

    def unfreeze(self, role):
        return self.each_handle(role, ntdll.NtResumeProcess)

    def screenshot(self, role, out):
        return False

    def cleanup(self):
        pass

    # The rest is only used in this file

    def processes(self, role):
        """(pid, program) of everything started from this role's copy of the game, so never the real one."""
        folder = os.path.normcase(self.data / f"game-{role}")
        pids = (wintypes.DWORD * 16384)()
        used = wintypes.DWORD()
        kernel32.K32EnumProcesses(pids, ctypes.sizeof(pids), ctypes.byref(used))
        found = ((pid, image_path(pid)) for pid in pids[:used.value // ctypes.sizeof(wintypes.DWORD)] if pid)
        return [(pid, path) for pid, path in found if path and os.path.normcase(path.parent) == folder]

    def each_handle(self, role, func):
        processes = self.processes(role)
        for pid, _ in processes:
            if handle := kernel32.OpenProcess(PROCESS_SUSPEND_RESUME, False, pid):
                func(handle)
                kernel32.CloseHandle(handle)
        return len(processes)
