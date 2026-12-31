# AnimDataLoader: guide for creature authors

Skyrim reads the animation data of every creature from two big files, `meshes/animationdatasinglefile.txt` and `meshes/animationsetdatasinglefile.txt`. A new creature with its own project HKX must be listed in both. If two mods each ship a copy, only one copy is read and the other mod's creature is missing from it. In our tests, a creature without this data still swims, but never attacks.

With AnimDataLoader your mod ships only its own small text files and a one-line manifest. The plugin adds them to the two big files in memory while the game loads. Nothing on disk is changed.

It covers the animation data only. You still need the creature's HKX files (project, character, behaviour, skeleton, animations), meshes and plugin records.

From version 1.1 on, the plugin also reads full single files from mods that ship them, so an existing mod does not have to change. The small files are still the better choice for a new mod: they work with every mod manager and with manual installs, take a few KB and never hide another mod's files. Loose single files can also be overwritten by Pandora if a player has not given it its own output mod. Small files, and single files inside a BSA, are safe from that.

## What to ship

`MyCreatureProject` stands for the file name of your project HKX without `.hkx`. Paths are relative to `Data`. The folder `example` has a full set to copy.

| File | Contents |
|---|---|
| `SKSE/Plugins/AnimDataLoader/MyCreature.txt` | Manifest: the project name. Any file name that no other mod uses |
| `meshes/animationdata/MyCreatureProject.txt` | HKX files, clips, speeds, events |
| `meshes/animationdata/boundanims/anims_MyCreatureProject.txt` | Movement and rotation of each clip |
| `meshes/animationsetdata/MyCreatureProjectData/MyCreatureProject.txt` | List of set files, normally one line: `FullCharacter.txt` |
| `meshes/animationsetdata/MyCreatureProjectData/FullCharacter.txt` | Attacks and animation files |

- **Do not ship either single file.** If yours wins, it hides the edits another mod makes to existing creatures, and players without the plugin are back to conflicts.
- List AnimDataLoader as a requirement.
- Use a project name that no vanilla creature and no other mod uses. Your own prefix helps.
- The manifest must be a loose file. Everything under `meshes` can be loose or in your plugin's BSA. Both are tested in game.
- A creature that never attacks can leave out the `animationsetdata` files.

## The files

The `<-` notes are explanations. They must not be in the real files.

### Manifest

```text
# Text after # is ignored
MyCreatureProject
```

One project per line, so one manifest can list several creatures.

### `animationdata/MyCreatureProject.txt`

```text
1
3                                    <- number of HKX files that follow
Behaviors\MyCreatureBehavior.hkx
Characters\MyCreature.hkx
Character Assets\skeleton.HKX
1                                    <- 1 = there is a boundanims file
Attack_Bite.hkx                      <- name of the clip generator in the behaviour
2                                    <- motion number, see the boundanims file
1                                    <- playback speed
0                                    <- crop start
0                                    <- crop end
3                                    <- number of events
preHitFrame:0.4                      <- event:time in seconds
HitFrame:0.5
attackStop:1.4
                                     <- an empty line ends the clip
```

Repeat the part from the clip name to the empty line for every clip generator in the behaviour.

### `boundanims/anims_MyCreatureProject.txt`

```text
2                                    <- motion number
1.5                                  <- duration in seconds
1                                    <- number of position keys
1.5 0 0 0                            <- time x y z
1                                    <- number of rotation keys
1.5 0 0 0 1                          <- time, then the rotation as a quaternion x y z w
                                     <- an empty line ends the motion
```

One entry per animation file. A clip that moves the creature forward has a positive y, such as `2 0 360 0` for 360 units in 2 seconds.

### `FullCharacter.txt`

This is the simple case, for a creature without weapon-dependent sets.

```text
V3
0
0
1                                    <- number of attacks
attackStart_Bite                     <- attack event, the same as in the race record
0
1                                    <- number of clips for this attack
Attack_Bite.hkx                      <- clip name, the same as in the animationdata file
3                                    <- number of animation files, then three lines for each
3408600350                           <- hash of the folder
494553375                            <- hash of the file name
7891816                              <- always this number (hkx)
```

The two hashes come from the folder and file names, so yours are different. `hashes.py` writes these lines for you, including the count:

```text
python hashes.py "C:\MyMod\meshes\actors\MyCreature\Animations"
```

It only lists files directly in that folder. It needs Python 3.

## Rules

The game does not check these files, and a wrong line can crash it. The plugin checks them first and skips a creature that breaks a rule:

- Exactly one space between numbers, and no spaces at the end of a line.
- Exactly one colon per event.
- No clip name that starts with `#`.
- Set files start with `V3`.
- Longest line: 257 characters for names, 509 in set files, 1021 in data files, 125 in boundanims files, and 61 for speed, crop and event count.
- Windows and Unix line endings both work.

## Check that it works

Start the game once and open `Documents/My Games/Skyrim Special Edition/SKSE/AnimDataLoader.log`. For a creature that attacks, look for two lines. With the files in `example` they are:

```text
animation data: added MyCreatureProject (53 lines)
animation sets: added MyCreatureProject (20 lines)
```

Then fight the creature in game. Seeing it move is not enough.

| In the log | Meaning |
|---|---|
| `ERROR, skipped MyCreatureProject: ...` | A file is missing or breaks a rule. The text names the file or line. Other creatures still load |
| `is already in the single file, left as it is` | An installed mod has a single file that lists this creature, so your small files were not used. Check that your own mod does not ship one |
| `WARNING, ... is not a clip name in the AnimationData file` | The attack names a clip that does not exist, often `Attack_Bite` in one file and `Attack_Bite.hkx` in the other. That attack may not work |
| `WARNING, ... uses motion number ...` | The clip points to a motion that is not in the boundanims file |
| `added mycreatureproject from mod ...` | The creature came from a full single file in that mod, not from small files |
| `has other data for ... existing project(s), not used` | That mod changes creatures that are already loaded in another version. Only one version can be used |
| `has no set files, so it gets no attacks` | There are no `animationsetdata` files for it. Fine for a creature that never attacks |
| `the installed single file is not valid` | The winning single file is damaged. No creature is added |
| `made for game version 1.7.104 only` | The game is another version, and the plugin does nothing |

There is no log at all if SKSE did not load the plugin. The files are read when the game starts, so restart it after every change.

## License

AnimDataLoader is under GPL-3.0 with a modding exception. The files in `example` are free to use: copy and change them for your mod under any terms you like. The data you write for your own creature is yours.

## Limits

- Only new projects. It cannot change a creature that is already in the single files, or combine two edits of one.
- Game version 1.7.104 only.
