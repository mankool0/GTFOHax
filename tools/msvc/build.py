#!/usr/bin/env python3
"""Build the mod with Microsoft's compiler on Linux, using Wine. See README.md."""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
DATA = Path(os.environ.get("GTFOHAX_MSVC_HOME") or "~/.local/share/gtfohax-msvc").expanduser().absolute()
VS = DATA / "vs"
READY = VS / ".ready"  # written last, so that an interrupted setup is started over

MSVC_WINE = "https://github.com/mstorsjo/msvc-wine"
MSVC_WINE_COMMIT = "38ecd7f1e1d8a0d247e68e1c35499ae089b4fe02"
LICENSE = "https://go.microsoft.com/fwlink/?LinkId=2086102"


def die(msg):
    sys.exit(f"error: {msg}")


def windows_path(path):
    return "Z:" + str(path).replace("/", "\\")


def setup(env, accept_license):
    if not accept_license:
        die(f"the first run downloads Visual Studio's build tools (1.2 GB, 6 GB installed) to {DATA}.\n"
            f"Read their license at {LICENSE} and pass --accept-license if you agree to it.")
    if not shutil.which("msiextract"):
        die("msiextract is missing, install msitools")
    scripts = DATA / "msvc-wine"
    if not scripts.exists():
        subprocess.run(["git", "clone", "-q", MSVC_WINE, scripts], check=True)
    subprocess.run(["git", "-C", scripts, "checkout", "-q", MSVC_WINE_COMMIT], check=True)
    shutil.rmtree(VS, ignore_errors=True)
    subprocess.run([sys.executable, scripts / "vsdownload.py", "--accept-license", "--architecture", "x64",
                    "--dest", VS], check=True)
    subprocess.run(["bash", scripts / "install.sh", VS], check=True, env=env)
    READY.touch()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--config", choices=["Release", "Debug"], default="Release")
    p.add_argument("--rebuild", action="store_true", help="build everything again")
    p.add_argument("--packages", type=Path, default=REPO / "vcpkg_installed", metavar="DIR",
                   help="vcpkg_installed folder from a Windows build (default: the one in the repository)")
    p.add_argument("--no-parallel", action="store_true", help="compile one file at a time, if the build hangs")
    p.add_argument("--accept-license", action="store_true", help="accept the license of Visual Studio's build tools")
    args = p.parse_args()

    if not shutil.which("wine"):
        die("wine is missing")
    packages = args.packages.absolute() / "x64-windows-static/x64-windows-static"
    if not (packages / "include/ft2build.h").exists():
        die(f"no FreeType in {packages}, see --packages and README.md")
    if not (REPO / "imgui/imgui.h").exists():
        die("imgui is missing, run: git submodule update --init")

    DATA.mkdir(parents=True, exist_ok=True)
    env = {"WINEDEBUG": "-all", **os.environ, "WINEPREFIX": str(DATA / "prefix"),
           "WINEDLLOVERRIDES": "winemenubuilder.exe=d"}
    if not READY.exists():
        setup(env, args.accept_license)

    # No /m: MSBuild can't start its worker processes in Wine
    r = subprocess.run([VS / "bin/x64/msbuild", "GTFOHax.sln", "/nologo", "/v:minimal",
                        f"/t:{'Rebuild' if args.rebuild else 'Build'}",
                        f"/p:Configuration={args.config}", "/p:Platform=x64",
                        f"/p:ForceImportBeforeCppTargets={windows_path(HERE / 'wine.props')}",
                        f"/p:GtfoPackages={windows_path(packages)}",
                        f"/p:GtfoParallel={'false' if args.no_parallel else 'true'}"], cwd=REPO, env=env)
    if r.returncode:
        die("the build failed")
    print(f"built in {REPO / 'x64' / args.config}")


if __name__ == "__main__":
    main()
