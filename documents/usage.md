# Using it

A Commodore Plus/4 (the 264), with 64K or the Hannes 256K, on the Olimex ESP32-P4-PC board or on a PC. It needs its ROMs : `roms.md`.

## Building it

In `source/plus4` :

| | |
| --- | --- |
| `make emulator` | The PC version, `build/plus4`. It needs CMake, a C compiler and SDL3 |
| `make run ARGS="..."` | The same, then run it in `source/runtime/storage` |
| `make windows` | The Windows version, built on Linux |
| `make compile` | Build it for the board. It needs PlatformIO |
| `make upload` | The same, and send it |

## What can be started

| File | What it is | How |
| --- | --- | --- |
| `.prg` `.p00` | A program | Put into memory, then `RUN`, or `SYS` if it isn't BASIC |
| `.d64` `.d71` `.d81` | A disk | Put in drive 8, then `LOAD"*",8,1` and `RUN` |
| `.tap` | A tape | Put in with PLAY pressed, then `LOAD"",1,1` and `RUN`, or `SYS` |
| `.crt` `.bin` `.rom` | A cartridge | Plugged in, then power on. One in two files, `name (Low ROM).crt` and `name (High ROM).crt`, is plugged in whole |

It runs flat out until the program has started, and while a tape is being read. Some cartridges start from a function key, and say so.

## The PC version

`build/plus4 -storage <directory> [options]`. The directory is its SD card : every file below is inside it.

| Option | |
| --- | --- |
| `<file>` | Start this file, from anywhere on the PC. It can be before or after the options |
| `-start <file>` | Start one that is on the storage |
| `-load <file>` | Start a program, disk, tape or cartridge |
| `-8` `-9` `-10` `-11 <what>` | What is in that drive : a disk image, or a directory |
| `-tape <file>` `-cart <file>` | A tape, with PLAY pressed ; a cartridge |
| `-pal` `-ntsc` | 50Hz, or 60Hz. It is 50Hz if not given |
| `-64k` `-256k` | Without, or with, the Hannes 256K |
| `-turbo` `-noturbo` | The CPU as fast as there is time for, or its own speed |
| `-keyjoy <n>` | The numeric keypad is joystick 1 or 2 ; 0 for numbers |
| `-type <text>` | Type this once BASIC is ready. `\n` is RETURN |
| `-speed <n>` `-frames <n>` | 1 to 16 times, or 0 for flat out ; run this many frames, then close |
| `-screenshot <file>` `-dump <file>` `-wav <file>` | Save the picture (PPM), the 64K and the registers, or the sound |
| `-debug` `-break <address>` | Start stopped in the debugger, or stop when the CPU gets there |
| `-noconfig` | Ignore the settings |
| `-headless` `-control [port]` | No window or sound ; let `control.py` control it |

## The board

Put disks and programs on the SD card, in `/software/commodore-plus4`.

## Keys that aren't the Plus/4's

| | |
| --- | --- |
| Ctrl-F11 | The menu |
| Scroll Lock | The debugger |
| Ctrl-F12 | The turbo CPU |
| Ctrl-Escape | Restart |

A swap list is a `.lst` file with the disks' names, a line each, in their folder.

## The menu

The arrows move and change, RETURN chooses, and ESC goes back.

| | |
| --- | --- |
| Start a program | Any file above : it powers on, and starts it |
| Restart, Reset button | Power off and on ; the button, which keeps the memory |
| Drive 8 to Drive 11 | A disk image, or a folder |
| Load and run the tape | The one that is in, or if there is none it asks for a file |
| Tape, PLAY, Rewind | |
| Tapes load | "Fast" gives LOAD, and the loader called Novaload, what they want at once, and is as fast as it can be for a game with another loader. "Real" is as slow as one |
| Cartridge | |
| PAL or NTSC, Memory | |
| CPU | Normal, or turbo : only the CPU is faster. Games that count cycles run too fast |
| Speed | Normal, or flat out : everything is faster |
| First joystick, Numeric keypad, Volume | |

They are kept in `plus4.cfg`, in `/software/commodore-plus4` on the board.

## Disks

Drives 8 to 11 are SD2IECs : each is in a directory or a disk image. BASIC's `DIRECTORY`, `DLOAD`, `DSAVE`, `HEADER`, `COPY`, `SCRATCH` and `COLLECT` work, and so do sequential files. A directory's sub-directories and images are shown as `DIR` : go into one by sending `CD` to the drive.

## The debugger

| Key | |
| --- | --- |
| F1 | Restart |
| F5, Escape, Scroll Lock | Run |
| F6 | Run to the line chosen |
| F7, F8 | Step ; step over a `JSR` |
| F9 | The breakpoint, on or off |
| Up, Down, Page Up, Page Down | Choose a line |
| F2, Home | Back to where the CPU is |
| 0-9 A-F | The code's address. With Shift, the memory's |
| Left, Right | The memory, 16 bytes back or on. With Shift, 160 |
| R | The memory as the CPU sees it, or the RAM |
| Tab, held | The picture |

## Controlling it from the PC

`source/scripts/control.py` controls the emulator from a PC while it runs : the board, over its USB-C cable, or with `-r` the PC version, if that was started with `-control`. In the Windows and Linux downloads it is beside the emulator, as `control.py`, and needs Python 3. It copies files, starts programs, presses keys, takes pictures, reads and changes memory, and measures the speed. [control.md](control.md) has all its commands, as `-h` does.

```
control.py shot   save the display, as shot.png
```

## The launcher

On a board with the launcher, which keeps several systems in its flash, **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift. The machine is stopped at once, as when the board is reset. Without the launcher it does nothing.
