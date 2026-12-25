# commodore-plus4

### Commodore Plus/4 emulation on the ESP32-P4-PC board

This is an emulator of the Commodore Plus/4, of 1984, for the Olimex ESP32-P4-PC (HDMI, USB keyboard and gamepads, SD card) and, with the same code, for a PC. Its ROMs aren't here : `documents/roms.md` says which they are, and where they go.

| | |
| :-: | --- |
| **Programs** | `.prg`, disks (D64, D71, D81), tapes and cartridges start from the menu. |
| **The picture and sound** | The TED's, a line at a time, PAL or NTSC. |
| **Memory** | 64K, or the Hannes 256K. |
| **The menu (Print Screen)** | Drives, tape, cartridge, speed and joysticks. |
| **The debugger (Scroll Lock)** | Registers, code, the TED and memory. |

```
make -C source/plus4 run         on the PC
make -C source/plus4 upload      on the board
```

## Documents

| In `documents/` | |
| --- | --- |
| `install.md` | Putting a ready made version on the board, or on Windows |
| `roms.md` | The ROMs it needs, and where they go |
| `usage.md` | Building and using it : options, keys, menu, disks, `control.py` |
| `limits.md` | What it doesn't do, and its speed |
| `enhancements.md` | What it has that a real one doesn't |
| `validation.md` | Programs that were tried |
| `todo.md` | What is left to do |
| `components/` | A page for some of the parts |
| `development/` | For working on it. Start with `aistatus.md` |

It is under the MIT licence (`LICENSE`), with some parts by others (`NOTICE`).
