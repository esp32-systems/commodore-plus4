# control.py

`source/scripts/control.py` controls the emulator from a PC, while it runs. It is the same for all of these emulators. What is only for this one is in `machine.py`, beside it.

- **The board** is controlled through its USB-C port, the one that it is programmed by. It needs pyserial (`pip install pyserial`). `--port` is for a port that isn't /dev/ttyACM0. The board's log is off while it talks.
- **The PC version** has to have been started with `-control`. Then use `-r`, or `--port tcp:localhost:<port>` for another port.

```
python3 source/scripts/control.py <command> ...         the board
python3 source/scripts/control.py -r <command> ...      the PC version
```

`-h` lists the commands. `-t <seconds>` is how long `run` waits, and `-v` shows what is sent.

Numbers are in hex (`$` or `0x` may go before them, `#` for decimal), but counts of frames and seconds are in decimal.

## Files

| Command | What it does |
| --- | --- |
| `ls [dir]` | list the storage (SD card) |
| `get <file> [local]` | copy a file from the storage |
| `put <local> ... [file\|dir/]` | copy a file to the storage, or several into a directory |
| `rm <file> ...` | delete files, or empty directories |
| `mv <old> <new>` | rename a file |
| `mkdir <dir>` | make a directory |
| `new <image> [name] [id]` | make a new disk : .d64, .d71 or .d81 |
| `roms [local dir]` | put the ROMs in /systems/roms/commodore-plus4 (from build/roms/commodore-plus4) |

## Disks, tapes and cartridges

| Command | What it does |
| --- | --- |
| `tape <name \| ->` | put in a tape, or take it out |
| `cart <name \| ->` | put in a cartridge, or take it out |
| `play` | press the tape's PLAY |
| `stop-tape` | and STOP |
| `disk [drive] [name \| -]` | what is in the drives (8 9 10 11), or change it |
| `eject [drive]` | take a disk out |
| `start <file>` | start a file that is on the storage |
| `try <local>` | copy a file from the PC to the storage, and start it |

## The machine

| Command | What it does |
| --- | --- |
| `reset` | turn it off and on |
| `pause` | stop it |
| `resume` | and let it go on |
| `run <frames>` | run that many frames (in decimal), then pause |
| `status` | paused or not, and the frame count |
| `speed [n]` | show or set the speed : 1-16 times, 0 flat out |
| `bench [seconds]` | run flat out for a time (default 10) : its speed |
| `cores [seconds] [speed]` | what each core is doing (default : 10 seconds, real speed) |
| `turbo [0 \| 1]` | the CPU faster than the real one |
| `sound` | what was played in the last 10ms |

## Memory and registers

| Command | What it does |
| --- | --- |
| `peek [ram] <address> [count]` | show memory, as the CPU sees it ; ram : the RAM, even under the ROM and the chips |
| `poke [ram] <address> <byte> ...` | change memory |
| `stop` | stop in the debugger |
| `go` | go on from the debugger |
| `step` | run one instruction, and show the registers |
| `break [address]` | stop in the debugger when the CPU gets there ; none : never |
| `regs [reg=value ...]` | show the registers, or change them (PC A X Y SP P) |

## Keys and joysticks

| Command | What it does |
| --- | --- |
| `key <keys> ...` | press keys, one after another. Those joined with + go together (ctrl+shift+a) ; scroll is the debugger's |
| `resetkey` | press the reset button |
| `type <text>` | type it ; \n is RETURN |
| `joy [player] <moves> ...` | move a joystick : up down left right fire, one after another. Those joined with + go together (left+fire), and left:20 holds it for 20 frames, left:0 until the next |

## The picture

| Command | What it does |
| --- | --- |
| `shot [local]` | save the display, as a PNG file (default shot.png), or a .ppm |
| `menu` | the emulator's menu, as text |
| `screen` | the text on the screen |

Old words that still work : `cartridge` (cart), `disks` (disk), `dostart` (try), `mount` (disk), `peekram` (peek ram), `pokeram` (poke ram), `program` (start), `text` (screen), `umount` (eject).

A script can use it too : `import control`, `link = control.Link("tcp:localhost:6565")`, then `control.Run(link,[ "type","hello\n" ])`.
