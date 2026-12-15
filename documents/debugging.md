# The debugger, and control from the PC

## The debugger

**F10** stops the computer and shows the debugger, on the PC and the board. F10 again lets it run.

| Key | Does |
| --- | --- |
| F10, F5 | Run |
| F6 | Run to the line chosen |
| F7 | Step : one instruction |
| F8 | Step over : the same, but a routine called by `JSR` is run whole |
| F9 | Put the breakpoint on the line chosen, or take it off |
| Up, Down, Page Up, Page Down | Choose a line |
| Home | Back to where the CPU is |
| 0-9 A-F | Go to an address in the code : type all four digits |
| Shift and 0-9 A-F | The same, for the memory |
| Left, Right | The memory, 16 bytes back or on. With Shift, 160 |
| R | The memory as the CPU sees it, or the RAM under the ROM |
| Tab, held down | The picture, as far as it has been drawn |

In the code `>` is where the CPU is, and `*` the breakpoint. There is one breakpoint. It isn't put in
memory, so it can be in ROM, and programs that check themselves don't notice. The machine stops
before running what is there.

On the right is the TED : where it is in the frame, the mode, where it is reading from, the timers
and interrupts, then its registers as the CPU would read them. Looking doesn't change anything.

`-debug` starts the PC version stopped, and `-break <address>` with a breakpoint set.

## Control from the PC

`source/scripts/control.py` works the emulator from the PC : on the board through its USB-C port,
or the PC version if that was started with `-control`.

```
source/scripts/control.py send game.d64             copy it to the SD card, and start it
source/scripts/control.py -w type 'print 6*7\n'     type, and wait for READY.
source/scripts/control.py screen                    what is on the screen
source/scripts/control.py shot                      a picture of the display, shot.png

build/c264 -control                                 the PC version :
source/scripts/control.py -p screen                 the same, with -p
```

Run it with nothing after it for all it can do : files on the SD card, disks (making blank ones
too), tapes, cartridges, joysticks, the debugger, the CPU's registers and memory.

- The board needs `pyserial`. PlatformIO's Python has it : `~/.platformio/penv/bin/python`.
- Only one program can use the port, so stop `make serial` first. The log is off meanwhile.
- A disk put in this way isn't kept in the settings, as one chosen in the menu is.
- The PC version listens only to the PC it is on, at port 6565 (`-port <n>` for another).

Python programs can use it too, as the tests do (`source/apps/c264/test/machine.py`) :

```
import control
with control.Emulator() as e:                       # or Emulator(control.PC)
	e.breakpoint(0x2000)
	e.type("sys 8192\n")
	e.waitStopped()
	print(e.registers())
```

The commands sent are listed at the top of `source/library/ui/src/control.c`.
