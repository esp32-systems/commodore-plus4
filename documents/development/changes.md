# Changes

What has changed, newest first.

## 1st January 2027 : version 1.6

- **Ctrl-F11 opens the menu**, and closes it. It was Print Screen, which Windows and Linux use for a picture of the screen. Print Screen is now an ordinary key.
- **The Windows and Linux downloads have `control.py`**, which works the emulator from a script or the command line. It needs Python 3. `control.md` has its commands.
- `install.md` explains the launcher, which keeps several emulators on the board.

## 1st January 2027 : version 1.5

- **On the SD card, everything but the ROMs is in `/software/commodore-plus4`**, which was `/commodore-plus4`. Move yours, or it won't find them. That is the games, the disks, and the settings. The ROMs stay in `/systems/roms/commodore-plus4`.
- **The function keys are the computer's own again** : of those that controlled the emulator only Ctrl-F12 (turbo) is left, and the rest is in the menu (Print Screen).
- **On the PC, a file is started by its name by itself**, as the last thing on the line. `-start` is for one on the storage. `usage.md` has them.
- The parts that the emulators have in common are in one place, https://github.com/esp32-systems/components, as `source/shared`. Nothing is different to use. A `git clone` needs `--recurse-submodules`, or the first `make` fetches it.

## 29th December 2026 : version 1.4

- **On the SD card, the ROMs go in `/systems/roms/commodore-plus4`**, which were in `/roms`. **Everything else is in `/commodore-plus4`**, which was `/plus4`. Move yours, or it won't find them.
- **Tapes with Novaload load, and at once.** They all stopped at Novaload's title. Its bytes are now taken straight from the tape, as LOAD's are, unless the menu's "Tapes load" is "Real".
- **Moon Buggy and Tom Thumb load.** Their loader works out its speed from what the kernal's LOAD measured, which wasn't there after a quick LOAD.
- **The menu's lists start in `/commodore-plus4`**, if it is there and nothing has been chosen yet, and not at the top of the card.
- **The lists of files show everything.** What can't be used here is grey, after the rest.

## 28th December 2026 : version 1.3

- **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift, on a board that has the launcher.
- **`control.py` is the same in every one of these emulators.** What is only for this one is in `machine.py`, beside it. All the commands are in `documents/control.md`. Some have changed : `joy 1 ur` is `joy 1 up+right:0`, `run` takes its frames in decimal. It can `try` a file from the PC, and `shot` takes PNG or PPM.
- **The debugger's keys are the same in every one of these emulators.** F1 restarts, and F2 goes back to where the CPU is, as Home does. They are all in `documents/usage.md`.
- **The debugger's cycles are those since the frame began**, in decimal.
- **The debugger's names are green and its values cyan**, in columns.

## 26th December 2026 : version 1.2

- **Relative files.** `OPEN2,8,2,"NAME,L,"+CHR$(50)` makes one with records of 50 bytes, and the drive's `P` command goes to a record. They work in `.d64`, `.d71` and `.d81` images, as the real drives have them, and in directories, as `.rel` files (a byte with the records' length, then the records).
- **The bass is fuller.** What takes the DC out of the sound began at 67Hz, and is at 22Hz. The sound was compared with VICE's, and the rest is the same.

## 26th December 2026 : version 1.1

- **The board's green LED flashes while something loads.**
- **LOAD from a tape takes seconds**, as the kernal is given its blocks straight from the `.tap`. "Tapes load" in the menu has "Real" too.
- With PLAY down and nothing loading, the tape no longer runs on flat out.
- **"Load and run the tape" in the menu** runs the one that is in, and only asks for one if there is none.
- `flash.py` looks for the release where it is : `esp32-systems/commodore-plus4`.
- **The first joystick can have both ports** ("First joystick" in the menu). If there is a second gamepad, each has its own.
- **In a list of files, a letter goes to the first name that starts with it**, and again to the next. It replaces the digits, Home and End, which no other system had.

## 25th December 2026 : version 1.0

- **Version 1.0 is released.**

## 25th December 2026

- It follows the reference design : the layout, ROMs as files, the common framework, menu, keys, `control.py`, tests and documents. There is a Windows version.
- The CPU's timings are worked out, not from a table.
- The programs and ROMs are out of the whole history.

## 15th December 2026

- The emulator, and stages 0 to 6 of `plans.md`.
