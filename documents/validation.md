# Validation

What has been tried, from outside the project. "As VICE" is that the picture was put beside VICE 3.10's (`source/scripts/survey.py`) : most haven't been played.

| What | PC | What was seen |
| --- | :---: | --- |
| Klaus Dormann's 6502 tests, and his interrupt test | ✓ | Passed |
| Tom Harte's 65x02 tests | ✓ | All 2,440,000 passed |
| Games and demos as `.prg` (22) | ✓ | All as VICE |
| Tapes (11) | ✓ | All start |
| Tapes with Novaload (16) | ✓ | 15 get into the game, 29th December 2026. The memory after each part is the same with its bytes given at once as with its waves played, but for the clock, unused stack, and the kernal's times for a wave. Kung Fu Kid (Gremlin, side A) stops : its copy is bad, as its second block fails its checksum |
| Moon Buggy, Tom Thumb (another loader) | ✓ | They start |
| Cartridges | ✓ | All as VICE. Diag264 finds the RAM and ROMs good. NXG 264OS, Mouse Extension and Speedy Freezer do nothing useful, as in VICE |
| Alpharay ; Lykia Prologue and Pets Rescue (IEC) | ✓ | They start |
| Death Sector, Simple Soccer, Stab 'n Dash | ✓ | They start |
| Absolutely Fabulous, Crackers' Demo 5, Plus 4 FLI, Rocket Science | ✓ | They run |
| First Mod, Oxygene, Taurin (256K) | ✓ | They start. Taurin's test says that the 256K is good |
| Dream World, Future World, Xentrix's First (256K) | ✓ | They run. Dream World loads all its parts |
| Disks written here | ✓ | VICE's `c1541` agrees with each kind of image |
| On the board : BASIC, and Bruce Lee Anniversary Edition | | `PRINT 6*7` is 42, and the game's title is right, at full speed |

Those that don't run are in `limits.md`.

## Relative files

`python3 source/tests/runtests.py relative`, on the PC, 26th December 2026. BASIC makes files in a directory and in each kind of image, with records of 33 to 254 bytes and up to 3000 of them, writes in any order, changes part of a record, reads them back, and copies them. Then a checker that uses nothing of the emulator's reads the image as the disk's format says : the chain, the side sectors, the 1581's super side sector, the block map, and every record. It wasn't compared with a real drive, or VICE.

## The sound

The same program, of eighteen sounds, was run here and in VICE 3.11, and what each made compared, on 26th December 2026 : both voices at five volumes, the two together, noise at three speeds, and values of 0, `$3FE` and `$3FF`. The pitches are the same, and so are the proportions between the levels (ours is three quarters as loud throughout). Above 10kHz ours is quieter, as each sample is the average of what the TED did in it. It hasn't been compared with a real one.
