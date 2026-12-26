# Changes

What has changed, newest first.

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
