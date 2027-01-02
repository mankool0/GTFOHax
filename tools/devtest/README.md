# Two-instance test setup

Runs a GTFO host and a client on one PC (Linux or Windows), puts both in a level you choose, and can then
end the host in different ways to see how the client copes. No second Steam account is needed.

```sh
tools/devtest/devtest.py levels                         # list level codes
tools/devtest/devtest.py run R7A1                       # host + client, mod on the client
tools/devtest/devtest.py run R7A1 --mod both            # mod on: client (default), host, both or none
tools/devtest/devtest.py run R7A1 --host-exit quit      # ...then quit the host, PASS or FAIL
tools/devtest/devtest.py run R7A1 --host-exit eject --headless --dll other/GTFOHax.dll
tools/devtest/devtest.py run R7A1 --solo --recalls 20   # restore the level 20 times in one game
tools/devtest/devtest.py send host leave                # drive a running session by hand
tools/devtest/devtest.py stop
```

On Windows, start it with `py tools\devtest\devtest.py ...`.

`run` sets everything up the first time. Build the mod first: it loads the build it finds in `build` or
`x64` unless you pass `--dll`. Everything is kept in a data folder, `~/.local/share/gtfohax-dev` on Linux
and `gtfohax-dev` in your user folder on Windows. The mod uses the `GTFOHax.json` in `game-host` or
`game-client` in there, which starts out as a copy of yours. See `run --help` for all options.

## Requirements

- GTFO installed through Steam, which doesn't have to be running, and Python 3.11 or newer.
- What you need to build the mod, plus CMake 3.31 or newer (Visual Studio comes with one).
- 7-Zip.
- 15 GB for each of the two game copies. They take no extra space on btrfs or xfs.
- Linux: Proton (any version Steam installed, 9.0 is the tested one), util-linux and iproute2.

Steam, the game and Proton are found by themselves. If not, set `STEAM_DIR`, `GTFO_DIR` or `PROTON_DIR`.
`GTFODEV_HOME` changes the data folder.

## Tests

PASS and FAIL are about the games that have the mod (with `--mod none`, the one left behind). A game fails if
it crashes, hangs, or doesn't close when told to. INCONCLUSIVE means the situation to test never came about.

- `--host-exit` ends the host: `quit` closes the game normally, `close` is Alt+F4, `leave` goes back to the
  menu, `kill` ends the process like a crash, `freeze` suspends it like a lost connection. `eject` leaves the
  host alone and makes the client do what it does when the host is gone and the level can't be restored: abort
  the level and leave, which destroys it.
- `--client-exit quit|close|leave` ends the client instead.
- `--at generating|elevator|level|fail` picks the moment for either of them.
- `--wipes N` fails the expedition and reloads the checkpoint N times.
- `--recalls N` restores the level in place N times.

The games skip the intro, the menu and most of the elevator ride. `--waits` keeps them. Either way, the `wait` lines
show when each of them starts and ends, and how long it took to build the level. With `--seed N`, you get the same level
every time, except for the enemies. The game logs a checksum of it, so you can tell if a change affects what is built.

The games are silent unless you pass `--sound`. They run in Direct3D 11 unless you pass `--d3d12`.

`send` also takes `key CODE` to press a key (a Windows virtual key code, `0x2D` is Insert), `resize WIDTH HEIGHT`
to resize the window, `resize WIDTH HEIGHT borderless` to scale that resolution up to the whole screen, and `frametimes SECONDS` to measure frame times without a frame rate cap. `win` and `fail` end the
expedition, `back` then leads to the lobby, and `start` drops into the level again.

### Combat

These `send` commands test the aimbot and anything else that needs enemies and guns. Use them in a level, on a
`run LEVEL --solo --god` game:

- `scout` finds the direction with the most free space. `spawn` and `look` are relative to it, so send it first.
- `spawn ID DISTANCE MODE [YAW]` puts an enemy that many metres away, facing the player. ID is an enemy data
  block (24 is a Striker, 26 a Shooter, 28 a big Striker), MODE an `AgentMode` (4 is asleep, 0 just stands there).
- `look YAW PITCH` aims, in degrees.
- `gear SLOT INDEX` equips a weapon, and prints how many there are to choose from. Slot 1 is the main weapon,
  2 the special one. `wield SLOT` takes it in hand.
- `fire` shoots once. Every bullet that hits an enemy prints a `HIT` line with where it hit and which damage type
  the limb has.
- `info` prints what the features of the mod change, as that game sees it: the shadow distance, the fog, the health,
  infection and stamina of the players, and the enemies that are hurt or were hit last. Compare the host and the client to
  see who decides about what.
- `hurt AMOUNT [all|bots|SLOT]` hurts the player, everybody, the bots or one player slot (0 to 3). Don't use `--god`
  for this. `infect AMOUNT` infects the player; 1 is the most.
- `trace YAW SECONDS` looks to the side, and then prints how many degrees the view is away from the scouted direction
  every 50 ms. Shows how the aimbot moves the camera.
- `mouse X Y [down|up]` moves the mouse in the window and presses or releases the left button.
- `poke OFFSET BYTES` overwrites memory in the mod's DLL, to change a setting without clicking through the menu.
- `offsets SHOWN POSITION LIMBTYPE` tells it where the mod keeps the hit point marker. `marker` then prints it,
  and so do `fire` and `HIT`. It stays `none` while the aimbot is off, waits for its hold
  key, or has no enemy inside its FOV. The game copies come with the mod settings of your GTFO folder, in
  `GTFOHax.json`, so check those first. Sleeping enemies crouch, so `look 0 -4` at 6 metres needs a wide FOV.

These are for the other features. Distances are in metres, positions are the game's:

- `hold ACTION SECONDS VALUE...` holds one or more of the game's actions, such as 8 (fire), 7 (aim), 6 (use), 2 (walk
  forward, with a value of 1) or 10 (crouch). The game's `InputAction` has them all. Windows that are in the
  background don't get real input, so this is the way to press the trigger for longer than one shot.
- `record SECONDS [ACTION SECONDS VALUE...]` does the same, and prints every shot (`ray own` for the player's, with its
  origin, direction and spread), and how far the player moved, how much ammo and stamina it took, the recoil and the
  screen shakes. With a melee weapon, `charge` is how many seconds the first full charge took, and `damage` belongs to the
  last charged swing.
- `tap ACTION TIMES GAP` presses an action several times, GAP seconds apart.
- `interactions MAX` lists the closest things the use key has to be held for, and for how long.
- `watch SECONDS` prints with the time in milliseconds when such a bar is full, and when something changes: the health,
  state and item in hand of every player, how far somebody is revived and by how many, the player's ammo, powered
  generators, and placed sentries and mines. The clock is the same in both games, so send it to both to see when
  something arrives on the other PC. `press` is when the last `hold` or `tap` started.
- `shake KIND` shakes the view like `damage`, `melee`, `level` (explosions and rooms), `elevator` or `cough` do, and
  prints how far that moved and turned the camera. Stand still for it, and compare it with `none`.
- `melee SECONDS [STAMINA]` attacks with the melee weapon in hand (`gear 10 N`, then `wield 10`) and holds the button that
  long. Prints when the weapon changed its state, how strong a charged attack was when it was let go (`power`, 1 is full),
  and when and how often the blinks and sounds for "charged" and "about to swing" came. `MELEE` lines tell what was hit
  and, on the host, the health of the enemy. STAMINA is 1 unless you set it, as it changes the charge time. `melee info`
  prints the times and the damage of the weapon.
- `probe` prints the item in hand, the ammo, the health, infection, stamina and state of the player.
- `drama N` keeps the game in a `DRAMA_State`, such as 6 (combat) or 2 (exploration), whatever the enemies do. Stamina
  costs and recovers differently in combat. `drama` alone ends that. `breathing` lines show when the player starts and
  stops panting.
- `gears SLOT` lists the weapons for `gear`. New ones start empty: `load` fills the magazine. `item ID AMMO` puts a
  consumable or resource pack in the backpack (102 is a medi pack, 100 a full one).
- `warp X Y Z` teleports, `lookat X Y Z` aims at a position.
- `dimension` lists the dimensions of the level and which of them are outside, `dimension N` goes to one.
- `find NAMESPACE CLASS MAX` lists the closest objects of a class, and where they are on the screen. `-` is for classes
  without a namespace. Use it to check the ESP. `enemies DISTANCE` lists the enemies, where they face, and how many
  normal, weakspot and armor limbs they have. `killall DISTANCE` kills them, on the host. `types` lists all enemy types
  with their ids.
- `drift SECONDS` compares the position that the game keeps for every enemy with where it really is. On a client, they
  differ for flyers and some squid bosses.
- `puzzle list|start|solve|stop [N]` is for the scans of the level, `scans` shows how far they are. `puzzle finish`
  solves all that are active.
- `door list|goto|use|lock|info [N]` is for the security doors. `list` prints their state and what the game writes at
  them, `use` does the next thing the door needs (the key, the power cell, the scan, ...), as if this player did it.
  `goto N DISTANCE` can be negative, for the other side of the door.
- `hack goto|start|solve|info|status` goes to the closest lock that can be hacked and plays the minigame. `solve` is
  for when Instant Hack is off.
- `realterminal on|off` uses the closest terminal, `page N` opens a page of the game's menu (0 closes it) and
  `settingsfield on|off` opens a text box in it. Hotkeys of the mod must not trigger while typing there.
- `terminals` lists the terminals with a password, an uplink or a reactor, with the codes that this game would accept.
  `terminals all` lists the others too. `realterminal goto N` teleports to one of them, and `realterminal on N` uses it.
  `type LINE` then enters a line there, such as `uplink_connect IP`, `uplink_verify CODE`, `reactor_startup`,
  `reactor_verify CODE` or a password, and `screen N` prints the last lines on it. `puzzle finish` solves the scan that
  starts a reactor, and `reactor` skips its warmup or wave, on the host. R7C3 has an uplink, two corrupted ones and a
  password, R4B1 a reactor.
- `measure SECONDS` prints every change of the players' health, the ammo, and the health and foam of the enemies and the
  weak doors, when an enemy freezes and for how long, and how fast each turret fired. At the end it adds up the balls of
  foam: who fired them, how strong they were and where they landed. Compare the host and the client.
- `tooldata` prints what the game's data says about natural healing, ammo, turrets, fog repellers, mines and foam on doors.
- `weakdoor list|goto|use|hit [N]` is for the weak doors. `goto N DISTANCE` can be negative, for the other side, and
  `spawn` then puts enemies further away from the door. `use` opens or closes it, and `hit N TYPE` damages it like an
  enemy (the game's `eDoorDamageType`).
- `items TEXT` lists the items with that in their name, with the ids for `item`.
- `detonate` sets off all mines, `setammo AMOUNT` sets how much ammo the player has for both guns and the tool.
- `stopbots` makes the bots stay where they are, so that they don't stand in the way. Only for the host.
- `booster PLAYER MODIFIER VALUE` gives a player a booster for this level, such as 3 (`HealSupport`) with 0.5 for 50 %
  more. PLAYER is the number `measure` prints, and 0 takes the booster away. Send it to both games, like the real ones.
  The game's `AgentModifier` has them all.
- `keydown CODE` and `keyup CODE` hold a key, for hotkeys that only work while they are down.

Some enemy types are leftovers that break the level when they spawn or get hit, such as 19 (`Striker_Boss`): the game
then throws an exception in every frame. The mod's menu doesn't offer those.

Offsets are hexadecimal and change with every build. They are the address `x86_64-w64-mingw32-nm GTFOHax.dll`
prints minus the DLL's image base, for example for `_ZN6AimbotL19hasExpectedHitPointE`,
`_ZN6AimbotL16expectedHitPointE` and `_ZN6AimbotL19expectedHitLimbTypeE`. Use a Debug build for this, Release
builds have no symbols.

`--headless` runs the games without a window, so you can keep using the PC. It is Linux only and needs
[gamescope](https://github.com/ValveSoftware/gamescope). `devtest.py screenshot client out.png` shows what
such a game looks like. With `--d3d12`, set `ENABLE_GAMESCOPE_WSI=0`, or gamescope makes the game recreate its
swap chain almost every frame. Screenshots can then show an old picture after a resize. To run two sessions
at once, set `GTFODEV_HOME` to another folder for the second one; each game needs 3 to 4 GB of video memory.

When the host leaves mid-level, the client normally becomes the new master and restores the level in
place: agents are destroyed and respawned while the game state stays `InLevel`. `--recalls` repeats that
restore, which is a much faster way to catch timing-dependent crashes than relaunching both games.

## How it works

- The host and the client each get their own copy of the game. The copies have a different company name in
  their data files, which gives each its own folder for saves, logs and crash reports. Your install, saves
  and Steam session are not touched.
- To undo everything, delete the data folder. On Windows also delete the `gtfodev-*` folders in
  `%USERPROFILE%\AppData\LocalLow` and `%TEMP%`. On Linux those are inside the data folder, in the Proton prefixes.
- The copies use [gbe_fork](https://github.com/Detanup01/gbe_fork), a Steam emulator with LAN lobbies.
- Nothing reaches PlayFab or Steam. On Linux both games run in a network namespace with no internet. On
  Windows only the emulator prevents it, by blocking connections that aren't local.
- The Steam ids in `devtest.py` are made up.
- `harness/` is a small DLL the emulator loads. It skips the PlayFab login the title screen waits for,
  creates or joins the lobby and starts the level. It is built separately and must never ship with the mod.

## Limits

- Progression is empty and nothing is saved online.
- The emulator never tells the game that a peer stopped answering, as Steam does. `--host-exit kill` and
  `freeze` make up for it by triggering the game's own timeout handling on the client after 10 seconds.
  The game would also wait for the bots to lose the host, which they never do, so that wait is skipped.
  By hand, follow `kill host` with `send client hosttimeout`.
- The Windows side was written on Linux and has only been run with Windows Python under Wine, where building
  the harness with Visual Studio could not be tried.
- Two games plus level generation take a while: allow about two minutes before both are in the level.
- After a game update, run `levels --refresh` and delete `game-host` and `game-client` so they are copied again.
  The harness uses the same offsets as the mod, so those need updating first.
- `system_linux.py` and `system_windows.py` hold everything that differs between the two.
