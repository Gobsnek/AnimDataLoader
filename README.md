# AnimDataLoader

By Gobsnek. Version 1.0.0.

An SKSE64 plugin for Skyrim Special Edition 1.7.104 that lets several new creature mods work together. Each mod ships only its own small animation data files, and the plugin adds them to the game's data in memory while Skyrim loads.

- To use it in a creature mod, read [authors/GUIDE.md](authors/GUIDE.md).
- To build it, read on.

## Build and test
`python tools/build.py --base DIR` builds `out/AnimDataLoader.dll` and runs the tests. It needs a MinGW-w64 g++ with C++20 and posix threads. `DIR` holds the game's own `animationdatasinglefile.txt` and `animationsetdatasinglefile.txt`. They belong to Bethesda and are not included. Without `--base` only the plugin is built. Name, author and version are in `src/release.h`. `python tools/package.py` then packs the downloads into `dist/`.

`tests/test.cpp` checks that all 429 vanilla projects pass the strict checks, that damaged files are rejected without affecting other creatures, the warnings, the stream and the call patch. `tests/host/host.cpp` is a stand-in for the game: it loads the finished DLL, calls the two patched addresses and writes the result.

## How it works
- The game loads each single file in one function, through one call to its file open function: `SkyrimSE.exe+0x53ecbe` (data) and `+0x542db4` (sets). Address Library IDs: loaders 32571 and 32624, open function 69839 at `+0xeceac0`.
- The plugin redirects these two calls. It reads the winning single file, adds the projects and returns an in-memory stream with the merged text, which the game's own parser reads. No file on disk changes.
- Creature files are read through the game's open function, so loose files and BSAs both work. Manifests are read from disk before that, so they must be loose.

## Safety
- Both call sites are checked before patching, and either both are redirected or neither.
- A creature is added to both files or to neither. An invalid creature is skipped and logged, and the others still load.
- If an installed single file is damaged, the game gets both files unchanged.
- On any other game version the plugin does nothing.

## Another game version
Find the two call sites and the open function in that `SkyrimSE.exe`, check that the stream layout in `src/stream.h` and the line limits in `src/merge.cpp` still hold, then change the constants in `src/plugin.cpp`. A matching address alone is not enough.

## Third-party notices
The finished DLL contains parts of the GCC and MinGW-w64 runtime libraries: see `docs/licenses.txt`.

The code, tests and documentation were written with AI tools (Claude and Codex).

## License
Copyright (C) 2026 Gobsnek. AnimDataLoader is free software under the GNU General Public License, version 3 (see `LICENSE`), with an additional permission for use with Skyrim, SKSE64 and other mods (see `EXCEPTIONS.md`). It comes with no warranty.
