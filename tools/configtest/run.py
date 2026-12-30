#!/usr/bin/env python3
"""Tests loading, converting and saving settings, without the game. Linux only, needs Wine.

Build the mod first (cmake --build build). This links its object files into a small program."""
import json
import os
import random
import re
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
BUILD = ROOT / "build"
OUT = BUILD / "configtest"
FLAGS = BUILD / "CMakeFiles/GTFOHaxDLL.dir/flags.make"
EXE = OUT / "configtest.exe"
ENV = {**os.environ, "WINEPREFIX": str(OUT / "prefix"), "WINEDEBUG": "-all", "WINEDLLOVERRIDES": "mscoree,mshtml=",
       "DISPLAY": "", "WAYLAND_DISPLAY": "", "CONFIGTEST_V1": "Z:" + str(HERE / "save-v1.json")}


def newer(target, *sources):
    return target.exists() and all(target.stat().st_mtime >= Path(s).stat().st_mtime for s in sources)


def build():
    OUT.mkdir(exist_ok=True)
    make = FLAGS.read_text()
    options = []
    for name in ("DEFINES", "INCLUDES", "FLAGS"):
        options.append(re.search(rf"^CXX_{name} = (.*)$", make, re.M)[1])
    compiler = f"x86_64-w64-mingw32-g++ -I{OUT} {' '.join(options)}"

    def run(command):
        subprocess.run(command, shell=True, check=True, cwd=BUILD)

    # The game's types take about a minute to compile, so do that only once
    source, header, test = HERE / "configtest.cpp", OUT / "globals.h.gch", OUT / "configtest.o"
    includes = [ROOT / "GTFOHax/globals.h", ROOT / "GTFOHax/framework/pch-il2cpp.h", ROOT / "GTFOHax/InputUtil.h", FLAGS]
    if not newer(header, *includes):
        (OUT / "globals.h").write_text(f'#pragma once\n#include "{ROOT}/GTFOHax/globals.h"\n')
        run(f"CCACHE_DISABLE=1 {compiler} -w -c -x c++-header {OUT}/globals.h -o {header}")
    if not newer(test, source, header, *(ROOT / "GTFOHax").glob("*/*.h")):
        run(f"CCACHE_DISABLE=1 {compiler} -w -c {source} -o {test}")
    objects = [o for o in BUILD.glob("CMakeFiles/GTFOHaxDLL.dir/**/*.obj") if o.name != "dllmain.cpp.obj"]
    if not newer(EXE, test, *objects):
        libraries = (BUILD / "CMakeFiles/GTFOHaxDLL.dir/linkLibs.rsp").read_text().replace("\n", " ")
        run(f"x86_64-w64-mingw32-g++ -s -static -o {EXE} {test} {' '.join(map(str, objects))} {libraries}")


def folder(name):
    path = OUT / "runs" / name
    if path.exists():
        path.chmod(0o755)
        shutil.rmtree(path)
    path.mkdir(parents=True)
    return path


def run_test(name):
    path = folder(name)
    if name == "backup_fails":
        shutil.copy(HERE / "save-v1.json", path / "GTFOHax.json")
        (path / "GTFOHax.log").touch()
        path.chmod(0o555)
    result = subprocess.run(["wine", EXE, name], cwd=path, env=ENV, capture_output=True, text=True, timeout=60)
    path.chmod(0o755)
    return result.returncode == 0, result.stdout + (result.stderr if result.returncode else "")


def kill_while_saving(count=25):
    """The save must hold either the old or the new settings, whenever the game dies."""
    path = folder("save_loop")
    save = path / "GTFOHax.json"
    leftovers = 0
    for i in range(count):
        process = subprocess.Popen(["wine", EXE, "save_loop"], cwd=path, env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        before = save.stat().st_mtime_ns if save.exists() else 0
        deadline = time.time() + 20
        while not save.exists() or save.stat().st_mtime_ns == before:
            if time.time() > deadline:
                process.kill()
                return False, "it never saved"
            time.sleep(0.005)
        time.sleep(random.uniform(0, 0.05))
        process.kill()  # SIGKILL, and Wine runs the program in this process
        process.wait()
        leftovers += (path / "GTFOHax.json.tmp").exists()
        try:
            assert json.loads(save.read_text())["Version"] >= 2
        except Exception as e:
            return False, f"run {i}: {e!r}"
    return True, f"  {count} kills, {leftovers} of them during a write\n"


def main():
    build()
    subprocess.run(["wineboot", "-i"], env=ENV, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    names = subprocess.run(["wine", EXE], env=ENV, capture_output=True, text=True, check=True).stdout.split()
    names.remove("save_loop")
    only = sys.argv[1:]
    jobs = {name: (run_test, name) for name in names}
    jobs["kill_while_saving"] = (kill_while_saving,)
    jobs = {name: job for name, job in jobs.items() if not only or name in only}

    failed = 0
    with ThreadPoolExecutor(6) as pool:
        futures = {name: pool.submit(*job) for name, job in jobs.items()}
        for name, future in futures.items():
            passed, output = future.result()
            failed += not passed
            print("PASS" if passed else "FAIL", name)
            print(output, end="")
    print(f"{len(jobs) - failed} of {len(jobs)} passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
