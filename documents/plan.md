# Commodore 264 emulator : plan

## Goal

Emulate the Commodore 264 (the machine sold as the Plus/4 : a 7501 CPU, the TED 7360, 64K,
BASIC 3.5 and the 3-plus-1, with the stock kernal) well enough to run the Plus/4's software
from disk, tape, cartridge and program files, on two targets from one set of code :

- the PC (Linux first ; SDL3) ;
- the Olimex ESP32-P4-PC board (HDMI, USB keyboard and gamepads, microSD card).

How far it has got is in [status.md](status.md), which is kept up to date with each stage.

A stage's heading ends in (done) when it is.

## Where the code comes from

| Part | From |
| --- | --- |
| The platform (display, input, sound, storage, system), the builds | `/aux/c364/cbm364` |
| The 7501 and its tests, the TED, the memory map, the keyboard | `/aux/c364/cbm364` |
| The drives (CBM DOS on directories and D64, D71, D81 images) | `/aux/claude/c65-emulator` : `c65_drive.c`, `c65_image.c` |
| The menu, the debugger, control from the PC | `/aux/claude/c65-emulator` as the model, rewritten for this platform |
| ROMs | VICE 3.10's `data/PLUS4` (data, not code) |
| How the hardware behaves | VICE 3.10's source (read, never copied), Commodore's own kernal and BASIC listings (`/aux/c364/cbm364/documents/source`) |

`/aux/c364/cbm364` is only read : nothing there is changed.

## Decisions

| Question | Decision |
| --- | --- |
| Model | The C264, with the stock kernals (318004-05 PAL, 318005-05 NTSC). No 364 : no speech, and not its kernal. The C16 and C116 are for later. |
| Video standard | **PAL by default** (most Plus/4 software is PAL), NTSC with `-ntsc` or from the menu. |
| Memory | 64K, and the Hannes 256K (`-nohannes` for 64K only). |
| Disks | Units 8 to 11 are **SD2IECs** : each is in a directory or a disk image of one of several drive types (D64, D71, D81). There is no 6502 in them, so programs that need their own code run in a 1541 don't work, as with a real SD2IEC. The fast loaders it knows are recognised, and their protocol done on the bus. |
| Traps | Taken when the CPU runs the `SEI` that starts each of the kernal's serial routines, so the ROM isn't changed and nothing is slower. |
| Code style | cbm364's : a banner on every file, a comment on every function, module prefixes (`MCH`, `TED`, `CPU`, `DRV`, `IMG`, `TAP`, `CRT`, `MNU`, `DBG`, `CTL`). |
| Tests | Everything can be run headless from the command line. `make test` runs the CPU's tests and the machine's. Pictures are compared with VICE's `xplus4`. |

## Layout

```
source/
  apps/c264/           the emulator : options, main loop, the ROMs built in ; test/
  library/cpu7501/     the CPU ; test/
  library/ted/         the TED
  library/c264/        the machine : memory, keyboard, cartridges, loading programs
  library/drive/       the drives (SD2IEC), disk images, fast loaders
  library/tape/        the datasette
  library/ui/          the menu, the debugger, control from the PC
  library/(platform)   system display input sound storage
  environment/         builds for the PC and the board
  roms/  scripts/
documents/             plan.md, status.md, loading.md, library/
```

## Stages

Each ends with something seen working, recorded in `status.md`.

### 0. The machine (done)

- cbm364's tree, as a C264, in PAL and NTSC.
- Done when : it boots to `READY.` with 60671 bytes free in both standards, the 3-plus-1
  starts from F1, and the CPU's and machine's tests pass.

### 1. Disk drives : SD2IEC (done)

- Units 8 to 11, each in a directory or a D64, D71 or D81. LOAD, SAVE, OPEN, `$`, the DOS
  commands, BASIC 3.5's disk commands, and block access (`#`, `U1`, `U2`, `B-P`).
- SD2IEC's own : `CD` into directories and images, swap lists (`autoswap.lst`, `XS:`), and
  the fast loaders it knows (ULoad Model 3, and Synergy's).
- Done when : DIRECTORY, DLOAD, DSAVE, SCRATCH and sequential files work in a directory and
  in each kind of image, and `c1541` agrees with what was written.

### 2. Programs, tapes and cartridges (done)

- `.prg` put in memory and run ; `.tap` on an emulated 1531 ; `.crt` and raw ROMs.
- Autostart : name any of these (or a disk) on the command line and it runs.
- Done when : the tapes load through the kernal and their own turbo loaders, and the
  plain cartridges start.

### 3. The Hannes 256K (done)

- $FD16 picks the 64K bank the CPU sees : bits 0-1 the bank, bit 7 set for $4000 up only,
  clear for $1000 up. Bank 3 is the stock 64K, there at power on and reset ; the TED always
  sees bank 3. As VICE's `plus4memhannes256k.c`. Fitted by default ; `-nohannes` without.
- Done when : a test sees four banks in both ways, and `software/256k`'s programs find it.

### 4. The software, and the TED's accuracy (done)

- `scripts/survey.py` runs every title in `software/` headless, and takes
  pictures ; the same titles in VICE to compare with.
- Fix what differs. Done when : each title runs, or the reason it doesn't is in `status.md`.

### 5. The menu and settings

- F12 : choose a disk, tape, cartridge or program ; PAL or NTSC ; speed ; reset.
- The settings are kept in `C264.CFG` on the storage.
- At the end : write part 2 of `loading.md`, how to load and run each type of file from the
  menu. (Part 1, from the command line, is written.)
- Done when : each type of file can be started from the menu, on the PC and the board, and
  `loading.md` says how.

### 6. The debugger, and control from the PC (done)

- F10 : registers, disassembly, memory, the TED's state, a breakpoint, step, step over.
- `scripts/control.py` : files, disks, typing, the screen, memory, registers, pictures.

### 7. Solder's SID Card

- A SID at **$FD40** (registers to $FD5D), or at **$FE80** (to $FE9D) instead, as the real
  card's address is chosen. `-sid`, `-sid fe80`, the menu and `C264.CFG` ; off if not asked for.
- The SID itself from `/aux/claude/c65-emulator`'s `library/sid` : a 6581, run from
  the C64's clock (985248 Hz). Its sound is mixed with the TED's. It does no volume register
  digis yet, and is worked out a sample at a time : an 8580 and the TED's clock, which VICE
  also has, could follow.
- The card's joystick port at $FD80 ($FD80-$FD8F). Not the Digiblaster (`Later`).
- Checked against VICE's `plus4-sidcart.c` and `xplus4 -sidcart`.
- Done when : a program that plays through the SID sounds as it does in VICE at both
  addresses, its frequencies are right in a `-wav`, writes go nowhere when the card is off, and
  the board still keeps up (the SID's cost is measured).

### 8. TED-X

- [ted-x.md](ted-x.md) says how it works : the TED's own five modes at twice the width (80 column
  text, 640 x 200, and 320 x 200 in 4 colours), from the computer's own memory, hidden until
  unlocked. It costs CPU time. After the debugger, as it will be needed.
- In this order, each with a test : the unlock and XID ; the fetches and the CPU's
  cycles ; text and its cursor ; the other
  two text modes ; bitmap ; multicolour bitmap ; scrolling and splits.
- `source/demos/tedx` : a demonstration of each, and `scripts/tedx.py`, which turns a .png into
  either bitmap. The debugger shows the TED-X registers.
- What turns out wrong in the specification is changed there.
- Done when : the demonstrations run on the PC and at full speed on the board, and everything in
  `software/` runs as it did, with TED-X fitted.

### 9. The board

- It compiles at every stage ; then run, measured and tuned : hot code in internal RAM, the
  second core for drawing.

### 10. Documents

- README, getting started, and one for each part of the library.

### Later, perhaps

- The C16 and C116 ; the 1551 ; writing tapes ; G64 images ; a Digiblaster ; the ACIA on a
  socket ; more banked cartridges (Multi Cart) ; relative files.

## Risks

- **TED timing.** Instructions are run whole, and a line is drawn at its end from the changes
  made in it. Each access to the TED is at its right cycle, but a demo that relies on more
  than that will differ. Stage 4 finds out how many do.
