# Loading and running things

How to load and run each type of file : [from the command line](#1-from-the-command-line), and
[from the menu](#2-from-the-menu).

## The types of file

| Extension | What it is | How it is started |
| --- | --- | --- |
| `.prg` `.p00` | One program | Put straight into memory, then `RUN` (or `SYS`, if it isn't a BASIC program) |
| `.d64` `.d71` `.d81` | A disk : 1541, 1571, 1581 | Put in unit 8, then `LOAD"*",8,1` and `RUN` |
| `.tap` | A tape | Put in the datasette with PLAY pressed, then `LOAD"",1,1` and `RUN`, or `SYS` for machine code |
| `.crt` `.bin` `.rom` | A cartridge | Plugged in, then power on |
| a directory | Unit 8, as an SD2IEC's SD card | Not started : see below |

Not for running : `.lst` (a list of disks to swap between), `.tzw` and `.kps` (music editors'
files), `.zip` (unpack it first), and `.txt`, `.diz` and `.png`.

## 1. From the command line

This is on the PC. (The board has no command line : use BASIC, as below, or the menu.)

### Start something

Name the file, and it is started. Put quotes round a name with spaces in it.

```
build/c264 "software/games/Sandris V1.2.prg"                    a program
build/c264 "software/games/Simple Soccer.d64"                   a disk
build/c264 "software/games/Alpharay (IEC).d81"
build/c264 software/tapes/Mazy.tap                              a tape
build/c264 "software/cartridges/Moria8 (Magic Cart).crt"        a cartridge
build/c264 "software/cartridges/Demon Attack (Low ROM).crt"     a cartridge in two files
```

- It runs flat out until the program has been loaded and started, and while a tape turns.
- **A cartridge in two files**, `name (Low ROM).crt` and `name (High ROM).crt` : name either,
  and both are plugged in.
- **Cartridges with a program on a function key** (SpeedScript is on F2) say so on the screen :
  press the key. F1 is the 3-plus-1 otherwise.
- Options can go with it, such as `-ntsc` for a program made for NTSC. `-nohannes` takes out the
  256K, and `-help` lists the rest.

### Put something in without starting it

| Option | Does |
| --- | --- |
| `-disk <file or directory>` | Puts it in unit 8 |
| `-disk9` `-disk10` `-disk11` | The same, for the other units |
| `-tape <file>` | Puts a tape in, with PLAY pressed |
| `-cart <file>` | Plugs a cartridge in |
| `-storage <directory>` | The directory that is the SD card. Unit 8 starts in it. It is the current directory if not given |

These can be used together, and with a file to start. For a program on two disks with two
drives :

```
build/c264 "demo (Side A).d64" -disk9 "demo (Side B).d64"
```

`-type` types for you, once BASIC is ready (`\n` is RETURN) :

```
build/c264 -disk "software/games/Simple Soccer.d64" -type 'DIRECTORY\n'
```

### Then, in BASIC

| Type | Does |
| --- | --- |
| `DIRECTORY` | Lists unit 8 (`DIRECTORY U9` for unit 9) |
| `DLOAD "NAME"` then `RUN` | Loads a BASIC program, or one started with RUN |
| `LOAD "NAME",8,1` | Loads to where it was saved from : for machine code, then `SYS` its address |
| `LOAD "*",8,1` | The first program on the disk |
| `DSAVE "NAME"` | Saves the program. It is written to the disk image, or as `name.prg` in a directory |
| `LOAD "",1,1` | The next program on the tape |

A name can end in `*` : `DLOAD "SAN*"`.

### Directories and disk images, from BASIC

A drive in a directory shows its sub-directories and disk images as `DIR`. Go into either by
sending `CD` to the drive :

```
OPEN 15,8,15,"CD:GAMES":CLOSE 15                  into a directory
OPEN 15,8,15,"CD:SIMPLE SOCCER.D64":CLOSE 15      into a disk image
OPEN 15,8,15,"CD←":CLOSE 15                       out again
```

`←` is shift and `=`. `PRINT DS$` shows what the drive thought of the last command.

**Changing disks** : if the directory has a text file `autoswap.lst`, with the name of a disk on
each line, `OPEN 15,8,15,"XS:AUTOSWAP.LST":CLOSE 15` puts the first one in.

### Keys

| PC | C264 |
| --- | --- |
| Esc, End | RUN/STOP |
| F1 F2 F3 F4 | f1 f2 f3 HELP |
| Alt | Commodore key |
| <code>`</code> | ESC |
| `[` `]` `'` `;` | `@` `*` `;` `:` |
| keypad `+` | `+` |

`-keyjoy 1` or `-keyjoy 2` makes the keypad a joystick : 8 4 6 2 move, 0 or 5 fires.

### If it doesn't run

- **It stops after loading, or a disk's program asks for unit 8** : it probably needs a real
  1541, to run its own code in. The drives here are SD2IECs, which can't. Look for a version
  that says IEC or SD2IEC. [status.md](status.md) lists those known.
- **`can't read`** in the terminal : the name is wrong, or needs quotes.
- **`Don't know how to start`** : the extension isn't one of those above.
- **It is the wrong speed, or the picture is torn** : try `-ntsc`.

## 2. From the menu

There is no menu yet : it is stage 5 of [the plan](plan.md), and this part is written when that
is done.
