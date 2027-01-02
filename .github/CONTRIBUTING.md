# Contributing

Bug reports, ideas and pull requests are all welcome. Please follow the [code of conduct](CODE_OF_CONDUCT.md).

## Issues

[Open an issue](https://github.com/mankool0/GTFOHax/issues/new/choose) if something doesn't work, if you can't build
the mod, or if you have an idea. Check first if the [newest commit](https://github.com/mankool0/GTFOHax/commits/master)
already fixes your problem.

Report security problems [in private](SECURITY.md) instead.

## Pull requests

For a large change, open an issue first, so that you don't do work that doesn't fit the mod.

The [README](../README.md#building) explains how to build the mod, and [docs/development.md](../docs/development.md)
how to debug and test it. Some things to know:

- **Both compilers:** the code has to compile with Visual Studio and MinGW. GitHub builds each pull request with both,
  but doesn't run the mod.
- **New source files** go in `CMakeLists.txt`, `GTFOHax/GTFOHax.vcxproj` and `GTFOHax/GTFOHax.vcxproj.filters`.
- **Texts in the menu** go in `GTFOHax/i18n/i18n.cpp`, in English and Chinese. If you don't know Chinese, say so in the
  pull request.
- **Generated code:** don't edit `GTFOHax/appdata` by hand. It's replaced
  [after a game update](../docs/development.md#after-a-game-update).
- **Style:** there's no formatter, so write your code like the code around it.

### Testing

Try your change in the game, in a Release build too, because it can break in ways that a Debug build doesn't. Many
features work differently for the host and the other players, so test both if yours could.

- [tools/devtest](../tools/devtest/README.md) runs a host and a client on one PC, without a second Steam account.
- [tools/configtest](../tools/configtest/run.py) tests the saves. Run it if you add or change a setting.

Write in the pull request what you tested, and what you couldn't test. Add screenshots if the change is visible.

## License

The mod is licensed under the [GPL-3.0](../LICENSE.md), and so is everything you contribute. If you use code from
another project, its license has to allow that. Say where the code is from.
