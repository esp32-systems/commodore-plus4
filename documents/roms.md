# ROMs

The Plus/4 needs five. None is in the repository, or built in.

## Where they go

**`/systems/roms/commodore-plus4/` on the SD card**, each as a file of its own, with the name it has below. Make the two directories, and put them there. There is nothing to build or join.

- If any is missing, or is the wrong size, the display lists it. It starts by itself when they are all there.
- Or send them from the PC to a board that is running, even one that is waiting for them : `python3 source/scripts/control.py roms`. It sends what is in `build/roms/commodore-plus4`, or in a directory given after it.
- **On the PC** the "SD card" is the `-storage` directory, so it is `systems/roms/commodore-plus4/` in that. If they aren't there, `roms/commodore-plus4/` beside the program is looked in.

## What is needed

| File | Bytes | What it is | SHA-256 |
| --- | --- | --- | --- |
| `kernal-318004-05.bin` | 16384 | The KERNAL, for PAL | `1f07270c43fc84d1556978e5bb3a6b08aa7b1253f2e46d1a452c89c972ae506b` |
| `kernal-318005-05.bin` | 16384 | The KERNAL, for NTSC | `5c094751e8bbac217726e25e0864769aacb76f606f2ab807e10d420a5209aaf3` |
| `basic-318006-01.bin` | 16384 | BASIC 3.5 | `cbf0c4dec44e3e203beaf09690e5c7f859b0eca164e789884161c8cb0e596567` |
| `3plus1-317053-01.bin` | 16384 | The 3-plus-1, low | `628eb4b01b8701e6fc5bd4b7e9e6573deae47e0b0f8b150b4022596501d5131d` |
| `3plus1-317054-01.bin` | 16384 | The 3-plus-1, high | `2e83bfdfd93a2d9e8adfe4bb302869a30eac12015f6b41302c9d1ed3bb83de16` |

The names are VICE's.

## Getting them

No project of the Plus/4's own was found that gives them away.

- **Your own Plus/4** : read from the chips.
- **VICE**, https://vice-emu.sourceforge.io/, has them in its `data/PLUS4` directory, which is where this project's came from (3.10). It is a well known emulator, not a pirate site, but nothing was found saying that Commodore's owners allow it.

The sums are of the files used here. They weren't compared with a new download.

## May they be published?

No. They are Commodore's, and BASIC is Microsoft's.
