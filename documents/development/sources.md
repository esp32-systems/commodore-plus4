# Sources

No code was copied from another emulator. VICE 3.10 was read, for how the hardware behaves, and run to compare with.

| Source | Used for |
| --- | --- |
| cbm364 (the owner's, MIT) | The 7501 and its tests, the TED, the memory map, the keyboard |
| c65-emulator (the owner's) | The drives. That code is the owner's own, not xemu's : compared with xemu on 25th December 2026 |
| The reference design's framework (the owner's) | `common display usb hid keyboard sound storage roms control`, the build and the runtime |
| VICE 3.10's `data/PLUS4` | The ROMs, which aren't published |
| Commodore's KERNAL and BASIC listings | How the ROMs behave |

The CPU's table of timings was xemu's. It was replaced by timings that are worked out, so the project is MIT.

## What isn't in the repository

The ROMs, games, demos, tapes and cartridges are others', and were taken out of the whole history on 25th December 2026, as was a paper about the TED-X. The owner's copy has the programs in `disks`.
