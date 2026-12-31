# AnimDataLoader

By Gobsnek. Version 1.1.0.

An SKSE64 plugin for Skyrim Special Edition 1.7.104 that lets several new creature mods work together. It adds the creatures of every mod to the game's animation data in memory while Skyrim loads. It reads the full single files that existing mods ship, and the small per-creature files of mods made for it.

- To use it in a creature mod, read [authors/GUIDE.md](authors/GUIDE.md).
- To build it, read on.

## Build and test
`python tools/build.py --base DIR` builds `out/AnimDataLoader.dll` and runs the tests. It needs a MinGW-w64 g++ with C++20 and posix threads. `DIR` holds the game's own `animationdatasinglefile.txt` and `animationsetdatasinglefile.txt`. They belong to Bethesda and are not included. Without `--base` only the plugin is built. Name, author and version are in `src/release.h`. `python tools/package.py` then packs the downloads into `dist/`.

`tests/test.cpp` checks that all 429 vanilla projects pass the strict checks, that damaged files are rejected without affecting other creatures, the warnings, the stream and the call patch. `tests/full.cpp` covers full files of other mods: finding them in Mod Organizer 2, Vortex and archives, conflicts, and damaged files. `tests/host/host.cpp` is a stand-in for the game: it loads the finished DLL, calls the two patched addresses and writes the result.

Version 1.1.0 was also run in Skyrim 1.7.104 with Mod Organizer 2: three creature mods with their own full single files (two loose, one in a BSA) and one with small files, all added in one run, and the three creatures with full files move and attack. Vortex is only tested with a simulated setup, and Nemesis and FNIS are not tested. With Pandora 5.0.0 preview, the plugin added six creatures from six mods on top of Pandora's output. Pandora needs its own output mod: otherwise it can overwrite the loose single files inside a creature mod.

## How it works
- The game loads each single file in one function, through one call to its file open function: `SkyrimSE.exe+0x53ecbe` (data) and `+0x542db4` (sets). Address Library IDs: loaders 32571 and 32624, open function 69839 at `+0xeceac0`.
- The plugin redirects these two calls. It reads the winning single file, adds the projects and returns an in-memory stream with the merged text, which the game's own parser reads. No file on disk changes.
- Creature files are read through the game's open function, so loose files and BSAs both work. Manifests are read from disk before that, so they must be loose.

- Full single files of other mods are looked for when the game opens the data file (`src/sources.cpp`):
  - Mod Organizer 2 (its `usvfs_x64.dll` is in the process): the enabled mods of the selected profile, read from their real folders in priority order. The profile is only used if this plugin is among its enabled mods.
  - Vortex (`Data/vortex.deployment.json`): the staging folder of every mod with a deployed file. That file has no order, so they are taken by name.
  - Every BSA in `Data`, also when loose files hide its copy.
- The winning file stays the base. Small files come next, then each full copy adds the creatures that are still missing. Movement data and attack sets of one creature always come from the same mod.
- A project that is already there is never changed or combined. If a losing copy has another version of it, the log says so.

## Safety
- Both call sites are checked before patching, and either both are redirected or neither.
- A creature is added to both files or to neither. An invalid creature is skipped and logged, and the others still load.
- A damaged full copy is skipped as a whole. If the winning single file is damaged, the game gets both files unchanged.
- On any other game version the plugin does nothing.

## Another game version
Find the two call sites and the open function in that `SkyrimSE.exe`, check that the stream layout in `src/stream.h` and the line limits in `src/merge.cpp` still hold, then change the constants in `src/plugin.cpp`. A matching address alone is not enough.

## Third-party notices
The finished DLL contains parts of the GCC and MinGW-w64 runtime libraries: see `docs/licenses.txt`.

The code, tests and documentation were written with AI tools (Claude and Codex).

## License
Copyright (C) 2026 Gobsnek. AnimDataLoader is free software under the GNU General Public License, version 3 (see `LICENSE`), with an additional permission for use with Skyrim, SKSE64 and other mods (see `EXCEPTIONS.md`). It comes with no warranty.
