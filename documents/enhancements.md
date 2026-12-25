# What it has that a real Plus/4 doesn't

What it lacks, or does differently, is in `limits.md`.

- **The Hannes 256K**, which was an add-on. It can be taken out.
- **Four SD2IEC drives**, with directories and D64, D71 and D81 images on the SD card.
- **Two fast loaders** that it knows : ULoad Model 3, and Synergy's.
- **A turbo CPU**, with the picture, sound and timers at their real speed.
- **Programs start from the menu**, with nothing to type.
- **USB** keyboards and gamepads. The numeric keypad can be a joystick.
- **A debugger**, and **control from a PC** by `source/scripts/control.py`.

## Will it upset old programs?

The 256K might, if a program writes to `$FD16` : choose 64K. The turbo CPU upsets programs that count cycles, and is off unless it is chosen.
