# GTFOHax

A mod menu for [GTFO](https://store.steampowered.com/app/493520/GTFO/) with an ESP, an aimbot, and many options for
your player, weapons and the level. It's a DLL that you load into the running game, on Windows or on Linux with Proton.

![The menu in a level, with the ESP showing two enemies and Full Bright turned on](docs/screenshot.jpg)

## Features

The menu has a tab for each of these. You can set hotkeys for many options, and a `(?)` next to an option explains it.

- **Player**
  - Godmode, infinite ammo, self revive, and buttons that give you health, ammo or disinfection
  - No recoil, no spread, full auto, and no glue gun cooldown
  - Movement speed, instant hacking, no fog, no view shake, and full brightness
  - Instant, solo and automatic scans *(host)*
  - Damage multipliers for enemies, turrets, you and your team *(host)*
- **ESP**
  - Enemies with boxes, skeletons, health, names and distance, with separate settings for visible ones
  - Items, resources, objectives, terminals and more, each with its own color and distance
- **Aimbot**
  - Moves your view, redirects your shots (Silent Aim), or fires them from right next to the target (Magic Bullet)
  - Target priority, aim FOV, and a marker that shows where the shot will hit
- **Misc**
  - Skipping the menu animations, and faster level loading
  - Enemy spawning
  - Menu colors and size, in English or Chinese
- **Config**
  - Multiple saves, and a hotkey to switch between them

Options marked *(host)* only work if you host the lobby. The menu marks them too. Godmode only protects you from
infection if you aren't the host.

## Usage

There are no downloads, so [build the mod](#building) first. Then start GTFO and run the injector. The DLL is
included in it, so you don't need any other file.

**Windows:** run `x64\Release\GTFOHax-Injector-v{version}.exe`. If the injection fails, run it as administrator.

**Linux:** install [protontricks](https://github.com/Matoking/protontricks), then run this in the repository:

```bash
protontricks-launch --no-bwrap --appid 493520 build/injector.exe
```

The menu is open once the mod is loaded.

| Key | What it does |
|---|---|
| Insert | Opens and closes the menu |
| Delete | Unloads the mod |

You can change both in the Misc tab.

The mod keeps its files in the game's folder:

- `GTFOHax.json` has the settings. Other saves are in `GTFOHax-saves`.
- `GTFOHax-shared.json` has what all saves share, such as the menu's keys, language and style.
- `GTFOHax.log` is the log. Include it if you [report a problem](https://github.com/mankool0/GTFOHax/issues/new/choose).

## Building

Clone the repository with its submodule:

```bash
git clone --recurse-submodules https://github.com/mankool0/GTFOHax.git
cd GTFOHax
```

If that fails because of the size, add `--depth=1`. After you pull changes later, run `git submodule update --init`.

### Windows

You need:

- [Visual Studio 2026](https://visualstudio.microsoft.com/) with the "Desktop development with C++" workload.
- [vcpkg](https://github.com/microsoft/vcpkg), set up like this in a folder of your choice:

  ```cmd
  git clone https://github.com/microsoft/vcpkg.git
  vcpkg\bootstrap-vcpkg.bat
  vcpkg\vcpkg integrate install
  ```

  If the build stops with an error about a missing baseline, see
  [issue #4](https://github.com/mankool0/GTFOHax/issues/4) for what to add to `vcpkg.json`.

Then open `GTFOHax.sln`, select the Release configuration, and choose Build > Build Solution. Or build it in the
Developer Command Prompt for Visual Studio:

```cmd
msbuild GTFOHax.sln /p:Configuration=Release
```

The results are in `x64\Release`:

- `GTFOHax-Injector-v{version}.exe`, the injector with the DLL in it
- `GTFOHax-v{version}.dll`, for other injectors

### Linux

You need CMake 3.31 or newer and the MinGW-w64 compiler:

```bash
# Fedora
sudo dnf install git cmake make mingw64-gcc-c++

# Debian 13, Ubuntu 26.04 or newer
sudo apt install git cmake make g++-mingw-w64-x86-64

# Arch Linux
sudo pacman -S git cmake make mingw-w64-gcc
```

Older versions of Debian and Ubuntu have the compiler, but their CMake is too old. Get a newer one from
[cmake.org](https://cmake.org/download/).

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```

The results are in `build`:

- `injector.exe`, the injector with the DLL in it
- `GTFOHax-v{version}.dll`, for other injectors

To build with Microsoft's compiler on Linux, see [tools/msvc](tools/msvc/README.md).

## Contributing

Bug reports, ideas and pull requests are welcome. [CONTRIBUTING.md](.github/CONTRIBUTING.md) has what you need to know
before you change something. Report security problems [in private](.github/SECURITY.md).

- [docs/development.md](docs/development.md) explains debugging, crash logs, the tests, and what to do after a game update.
- [tools/devtest](tools/devtest/README.md) runs a host and a client on one PC, without a second Steam account.

## License

[GPL-3.0](LICENSE.md). The mod uses [Dear ImGui](https://github.com/ocornut/imgui),
[kiero](https://github.com/Rebzzel/kiero), [MinHook](https://github.com/TsudaKageyu/minhook),
[JSON for Modern C++](https://github.com/nlohmann/json) and code generated by
[Il2CppInspector](https://github.com/djkaty/Il2CppInspector).
