# Limits

What it doesn't do, and what differs. As of 25th December 2026.

## What it doesn't do

- **Programs that run their own code in a 1541.** An SD2IEC hasn't got one. Known ones are below.
- DNP and G64 images.
- LOAD from a tape takes seconds : the kernal is given its blocks at once (Lift, over 7 minutes on a real one : 6 seconds on the board). Novaload is given its bytes at once too. **A game with another tape loader of its own** only goes as fast as the board can : UWOL takes 70 to 84 seconds there, and 107 or more on a real one.
- Writing tapes. The 1551 drive. The ACIA. Banked cartridges other than the Magic Cart.
- The C16, C116 and 364.

## Where it differs from a real one

- **Instructions are run whole.** Each use of the TED is at its right cycle, and a line is drawn at its end from the changes made in it.
- 50 frames a second on a 60Hz display : on the board one frame in five is shown twice.

## Programs that don't run

| | Where it stops |
| --- | --- |
| Ghosts'n Goblins, Turbo Outrun | They send code to the drive |
| Pets Rescue, Lykia Prologue : the `.d64`s | They look for a 1541. Both have IEC editions, which run |
| Giana Sisters | The same |
| Metamerism | At its loading picture |
| Plus4 XL, Return to Promised Land | At their choice of drive : they want an SD2IEC with a "VCPU" |

## Speed

Measured on the board on 25th December 2026, PAL. All are at full speed, 50 frames a second.

| | Of core 0 |
| --- | --- |
| BASIC, at READY. | 34% |
| Bruce Lee Anniversary Edition, its title | 29% |

The aim is under 25%. With the turbo CPU, on 15th December 2026, the 7501 ran at 10.3MHz at READY., and 13.6MHz copying memory with the screen off.
