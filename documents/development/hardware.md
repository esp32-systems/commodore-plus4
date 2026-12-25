# The hardware

| | |
| --- | --- |
| CPU | 7501 : a 6502 with a port at `$00` and `$01`, and no NMI. `../components/cpu7501.md` |
| TED | 7360 : picture, sound, timers, keyboard and interrupts. `../components/ted.md`, which has its timing |
| Clock | 1,773,447Hz PAL, 1,789,772Hz NTSC, at its fastest. About 1.14MHz with the screen on |
| Memory | 64K |
| Hannes 256K | `$FD16` : bits 0-1 are the 64K bank that the CPU sees ; bit 7 set, from `$4000` up, or clear, from `$1000` up. Bank 3 is the ordinary 64K, and the TED always sees it |

From VICE 3.10's source, read as facts, and Commodore's listings.
