# Security policy

## Supported versions

Only the newest commit on `master` gets fixes.

## Reporting a vulnerability

Please don't open a public issue. Use the
[private report form](https://github.com/mankool0/GTFOHax/security/advisories/new) instead, which only the maintainer
can read. Describe what somebody could do, how to reproduce it, and which commit you used.

The mod runs inside the game, with the same rights. These are examples of security problems:

- Another player in the lobby can run code on your PC or change your files because of the mod.
- A save that you got from somebody else does more than change settings.
- Another program can use the injector to get more rights, or to load a different DLL.

## What isn't a security problem

- **Crashes and other bugs:** [open an issue](https://github.com/mankool0/GTFOHax/issues/new/choose).
- **Warnings from antivirus programs:** the injector loads a DLL into another process, which they often block.
- **Problems in GTFO itself:** report those to its developer, 10 Chambers.
