# ted-computer

An emulator of the Commodore 264, the machine sold as the Plus/4, for a PC with SDL3 and the
Olimex ESP32-P4-PC board. [The plan](documents/plan.md) says what is being built, and
[the status](documents/status.md) how far it has got.

## Building

On a PC you need CMake, a C compiler and SDL3 ; for the board, PlatformIO (`pio`).

| Command | Does |
| --- | --- |
| `make` | The PC version, as `build/c264` |
| `make test` | The CPU's tests (downloaded once into `build/`), then the machine's |
| `make board` | The board version, compiled |
| `make upload` | The same, and flashed (`PORT=` the board's port, `/dev/ttyACM0` if not given) |
| `make serial` | The board's log |

## Running

```
build/c264 "software/games/Bruce Lee Anniversary Edition.prg"
```

A program, disk, tape or cartridge named is started. It is PAL ; `-ntsc` for NTSC. `-disk`
(and `-disk9` to `-disk11`) puts a disk image or a directory in a drive. `-help` lists the
rest. **F12** is the menu, to choose files and settings. [Loading and running things](documents/loading.md) explains each type of file.
**F10** is the debugger, and `source/scripts/control.py` works the emulator, on the board or the PC, from
a PC : see [debugging](documents/debugging.md).

The drives are SD2IECs : they read and write directories and D64, D71 and D81 images, but
don't run programs' own 1541 code.

## The layout

| Directory | What |
| --- | --- |
| `source/apps/c264` | The emulator : options, main loop, ROMs ; its tests |
| `source/library` | The platform (`system`, `display`, `input`, `sound`, `storage`) and the emulation (`cpu7501`, `ted`, `c264` the machine, `drive`, `tape`, `ui` the menu, settings, debugger and control from the PC) |
| `source/environment` | The builds, for the PC and the board |
| `source/roms` | The ROMs, from VICE 3.10's `data/PLUS4` |
| `source/scripts` | Tools |
| `documents` | The plan, the status, and the library's documentation |
| `software` | Software to test with |
