# Commodore 264 emulator : status

Kept up to date with each stage of [plan.md](plan.md). Last changed 15th December 2026.

| Stage | State |
| --- | --- |
| 0. The machine | **Done** |
| 1. Disk drives : SD2IEC | **Done** |
| 2. Programs, tapes and cartridges | **Done** |
| 3. The Hannes 256K | **Done** |
| 4. The software, and the TED's accuracy | **Done** |
| 5. The menu and settings | Not started. `loading.md` is written but for the menu's part |
| 6. The debugger, and control from the PC | Not started |
| 7. Solder's SID Card | Not started |
| 8. TED-X | Not started : [specified](ted-x.md) |
| 9. The board | Started : it runs, and boots to READY. at 2.9 times real speed |
| 10. Documents | Not started (the README is up to date) |

## Tests

The machine's 22 tests pass as a C264 : booting and the clock (PAL and NTSC), disks, the 256K, the
keyboard, the PC's keypad, the joysticks and the sound. The CPU's tests (Klaus Dormann's,
the interrupt test, Tom Harte's 2,440,000) passed earlier the same day ; the CPU hasn't
changed since.

## 0. The machine

- A C264 : 64K, the stock kernals (318004-05 PAL, 318005-05 NTSC), BASIC 3.5, the 3-plus-1.
- It was a C364 for a while. The 364's kernal, speech ROM and speech chip have been taken out,
  and `-plus4` with them, as there is now only the one machine.
- The PC's numeric keypad still types its characters, or is a joystick (`-keyjoy`).
- The board's test programs have been removed.

## 1. Disk drives

- Units 8 to 11 are SD2IECs, in a directory or a D64, D71 or D81. Checked : HEADER, DSAVE,
  DLOAD, COPY, SCRATCH, COLLECT, DIRECTORY, sequential files, `CD`, swap lists (`XS:`).
  `c1541` agrees with what is written in each kind of image.
- Two fast loaders, recognised by their drive code and acted out, not run (`fastload.c`) : ULoad
  Model 3, which the IEC editions of games use, and Synergy's, for its demos.
- **Not done** : relative files, DNP images. No key changes disks yet : the menu will.

## 2. Programs, tapes and cartridges

- A file on the command line is started : `.prg`, disks, `.tap`, `.crt` (plain and Magic Cart)
  and raw ROMs.

## 3. The Hannes 256K

- Fitted by default ; `-nohannes` takes it out. The test writes and reads all four banks, with
  the banking from $1000 and from $4000.
- Taurin's hardware test says `256K memory...o.k.` ; First Mod and Oxygene run as far as
  their first part.

## 4. The software

`source/scripts/survey.py` runs each title here and in VICE (with a 1541), and puts their
pictures side by side. That is what "as VICE" means here : most haven't been played, and the
sound hasn't been compared.

| What | Result |
| --- | --- |
| `.prg` games and demos (22) | All as VICE |
| Tapes (11) | All start |
| Cartridges | All as VICE. Diag264 finds the RAM and ROMs good. NXG 264OS shows a blank screen and a colon, Mouse Extension stops in the monitor and Speedy Freezer does nothing seen, and all three do the same in VICE. Demon Attack's two files are plugged in together |
| Alpharay ; Lykia Prologue and Pets Rescue (the IEC and SD2IEC `.d81`s) | Start |
| Death Sector, Simple Soccer, Stab 'n Dash | Start |
| Absolutely Fabulous, Crackers' Demo 5, Plus 4 FLI, Rocket Science | Run |
| First Mod, Oxygene, Taurin (256K) | Start |
| Dream World, Future World, Xentrix's First (256K) | Run, with their own fast loader. Dream World loads all its parts, A to G |

These don't run, as an SD2IEC has no 1541 in it to run their code :

| Title | Where it stops |
| --- | --- |
| Ghosts'n Goblins, Turbo Outrun | Sends drive code to $0500 |
| Pets Rescue, Lykia Prologue (the `.d64`s) | Looks for a 1541, doesn't find one, and goes round again. Both have IEC editions, which run |
| Giana Sisters | The same : it then waits for other hardware at $FDF0 |
| Metamerism | Stops at its loading picture, flashing the border : its loader didn't start |
| Plus4 XL, Return to Promised Land | Stop at their drive selector : the loader wants an SD2IEC with a "VCPU". (VICE isn't accurate enough for the second either) |

Lykia Prologue (C64) is for the C64, not this machine.

## To settle

- cbm364 is MIT, and the drive code came from c65-emulator, which is GPLv2 : before this is
  published.

## Speed on the board

Measured on the board (ESP32-P4, 360 MHz), PAL, with no limit. A real one's CPU is 1.77 MHz at
its fastest, and 1.14 MHz on average with the screen on.

| What | 7501 | Times real |
| --- | --- | --- |
| The CPU alone, flat memory : Klaus Dormann's test | 17.4 MHz | |
| The CPU alone : copying a page | 18.7 MHz | |
| The machine, screen off, copying a page | 7.0 MHz | 4.1 |
| The machine at READY. | 3.4 MHz | 3.0 |
| The machine, a BASIC loop | 2.3 MHz | 2.0 |
