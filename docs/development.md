# Development

How to debug the mod, test it, and update it after a game update. To build it, see the [README](../README.md#building).

## Debugging on Linux

You need GDB, binutils, Python 3 and protontricks:

```bash
# Fedora
sudo dnf install gdb binutils python3 protontricks

# Debian/Ubuntu
sudo apt install gdb binutils python3 protontricks

# Arch Linux
sudo pacman -S gdb binutils python protontricks
```

Make a Debug build, because Release builds have no symbols:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j$(nproc)
```

It creates `build/GTFOHax.dll` and `build/injector.exe`.

### Loading the DLL

Start GTFO, then load the DLL from your build folder:

```bash
protontricks-launch --no-bwrap --appid 493520 build/injector.exe "$PWD/build/GTFOHax.dll"
```

Without a path, the injector loads the copy of the DLL that was built into it, from a temporary file with a random
name. Pass the path for debugging: the scripts below look for `GTFOHax.dll` by name. It has to be a full path, because
the game would look for a relative one in its own folder.

### With VS Code

Install the [C/C++ extension](https://marketplace.visualstudio.com/items?itemName=ms-vscode.cpptools), then:

1. Start GTFO through Steam.
2. Run the `Inject DLL` task (Terminal > Run Task). It builds everything, waits for the game and loads the DLL.
3. Start the `Attach to GTFO` configuration in the Run and Debug panel, and pick the `GTFO.exe` process.

[scripts/gdb_load_symbols.py](../scripts/gdb_load_symbols.py) then loads the symbols of the DLL, so breakpoints work.

`Attach to GTFO` expects the game in `~/.local/share/Steam`. If yours is somewhere else, change `program` in
[.vscode/launch.json](../.vscode/launch.json).

These tasks are also there. Ctrl+Shift+B runs `Build All`.

| Task | What it does |
|---|---|
| `Build All` | Builds the DLL and the injector |
| `Build DLL Only` | Builds just the DLL |
| `Build Injector Only` | Builds the injector, and the DLL that goes into it |
| `Wait for GTFO Process` | Waits up to 100 seconds for the game to start |
| `Clean Build` | Deletes the `build` folder |

### With GDB

Run this in the repository:

```bash
gdb -p $(pgrep GTFO.exe)
```

```
(gdb) handle all nostop noprint
(gdb) source scripts/gdb_load_symbols.py
(gdb) load-symbols build/GTFOHax.dll
(gdb) break hooks.cpp:123
(gdb) continue
```

### Crash logs

`process_crash_stack.py` shows which code the addresses in a crash log belong to. It needs the exact Debug build that
crashed, loaded as `GTFOHax.dll`. Run it in the repository:

```bash
# The newest crash log
python3 scripts/process_crash_stack.py

# A certain log and build
python3 scripts/process_crash_stack.py /path/to/Player.log --dll build/GTFOHax.dll
```

For each address, it prints the source code around it, the closest function and the disassembly. It finds the newest
log by itself if the game's Proton prefix is in `~/.local/share/Steam` or `~/.steam/debian-installation`.

## Testing

- [tools/devtest](../tools/devtest/README.md) starts a host and a client on one PC and drops them into a level. It can
  end either of them in different ways, and has commands to test the features of the mod.
- [tools/configtest](../tools/configtest/run.py) tests loading, converting and saving settings without the game. It
  needs Linux, Wine and a build in `build`: `python3 tools/configtest/run.py`
- [tools/msvc](../tools/msvc/README.md) builds with Microsoft's compiler on Linux. Its Release builds are optimized
  differently and can break in ways that a MinGW build doesn't show.

## After a game update

The code in `GTFOHax/appdata` is generated from the game's files and has the addresses of its functions.

1. Build [this fork of Il2CppInspector](https://github.com/mankool0/Il2CppInspector), which has the necessary patches.
   You can also use the [original](https://github.com/djkaty/Il2CppInspector) with
   [these changes](https://github.com/djkaty/Il2CppInspector/issues/193).
2. Generate a C++ scaffolding project for each compiler from `GameAssembly.dll` and
   `GTFO_Data/il2cpp_data/Metadata/global-metadata.dat` in the game's folder:
   - The files of the one for GCC go in `GTFOHax/appdata/gcc`.
   - The files of the one for MSVC go in `GTFOHax/appdata/msvc`.
3. Build the mod, and fix the errors from game functions that changed.
