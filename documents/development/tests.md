# Tests

```
make -C source/plus4 emulator
make -C source/components/cpu7501/test
python3 source/tests/runtests.py
```

They need the ROMs, in `build/roms/commodore-plus4`, and the programs, in `disks`. A group's name after `runtests.py` runs only that, and the groups can be run at the same time.

| | |
| --- | --- |
| `cpu7501/test` | Klaus Dormann's tests, the interrupts, the disassembler, and Tom Harte's 2,440,000 |
| `machine` | Starting, the clock, the 256K, the joysticks, the sound, and the turbo CPU |
| `disks` | Saving, copying, deleting and listing, in a directory and each kind of image |
| `programs` | Games, demos, tapes and cartridges, each to the picture it should have |
| `control` | `control.py`, the keys, and the debugger |
| `menu` | The menu, and the settings |

`source/scripts/survey.py` puts each program's picture beside VICE's.
