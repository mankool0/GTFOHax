# MSVC builds on Linux

Builds `GTFOHax.sln` with Microsoft's compiler, linker and MSBuild running in Wine, through
[msvc-wine](https://github.com/mstorsjo/msvc-wine). Release builds are optimized while linking, which the MinGW
build doesn't do, so they can break in ways that a MinGW build doesn't show.

```sh
tools/msvc/build.py                     # Release, in x64/Release
tools/msvc/build.py --config Debug      # Debug, in x64/Debug
tools/devtest/devtest.py run R7A1 --solo --headless --dll x64/Release/GTFOHax-v1.24.dll
```

The first run downloads Visual Studio's build tools (1.2 GB, 6 GB installed) to `~/.local/share/gtfohax-msvc`.
Read [their license](https://go.microsoft.com/fwlink/?LinkId=2086102) and pass `--accept-license` if you agree.
`GTFOHAX_MSVC_HOME` changes the folder. Delete it to uninstall, or to get a newer compiler.

## Requirements

- Wine, git, Python 3 and msitools.
- The `vcpkg_installed` folder from a build on Windows, in the repository or passed with `--packages`. vcpkg
  itself isn't run in Wine.

## Limits

- The compiler is the newest one at the time of the download, and the packages are the ones in
  `vcpkg_installed`. Both can differ from CI.
- Compiling in parallel [hangs](https://github.com/mstorsjo/msvc-wine/issues/153) with some Wine versions. It works
  with 11.23. If it hangs, use `--no-parallel`.
- A Debug build needs Microsoft's debug runtime, which Proton doesn't have. To test one with devtest, copy these
  next to `GTFO.exe` in the devtest game folder:
  - `vs/VC/Redist/MSVC/*/debug_nonredist/x64/Microsoft.VC145.DebugCRT/*.dll`
  - `vs/Windows Kits/10/bin/*/x64/ucrt/ucrtbased.dll`
- Proton isn't Windows, so a build that works there can still fail on Windows.
