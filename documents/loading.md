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

F12 is [the menu](#2-from-the-menu), and F11 the next disk of a swap list.

### If it doesn't run

- **It stops after loading, or a disk's program asks for unit 8** : it probably needs a real
  1541, to run its own code in. The drives here are SD2IECs, which can't. Look for a version
  that says IEC or SD2IEC. [status.md](status.md) lists those known.
- **`can't read`** in the terminal : the name is wrong, or needs quotes.
- **`Don't know how to start`** : the extension isn't one of those above.
- **It is the wrong speed, or the picture is torn** : try `-ntsc`.

## 2. From the menu

**F12** opens the menu, on the PC and the board, and closes it. The computer stops while it is open.

| Key | Does |
| --- | --- |
| Up, Down, Page Up, Page Down, Home, End | Move |
| Return | Choose |
| Left, Right | Change a setting. In a list of files, Left goes up a folder |
| Letters | In a list of files, the next name that starts with them |
| Esc | Back, or closes the menu |

The files are those on the SD card. On the PC that is the directory given by `-storage`, or the
current one.

### Start something

Choose **Start**, go into the folder, and press Return on the file :

| File | What happens |
| --- | --- |
| `.prg` `.p00` | It is loaded and run |
| `.d64` `.d71` `.d81` | It goes in unit 8, and its first program is loaded and run |
| `.tap` | It goes in the datasette with PLAY pressed, and is loaded and run |
| `.crt` `.bin` `.rom` | It is plugged in and started. For a cartridge in two files, choose either |

Starting anything powers on first, and takes out any cartridge.

### Put something in without starting it

| Line | Does |
| --- | --- |
| Unit 8 to Unit 11 | Puts in the disk you choose. `(this folder)` makes the folder itself the disk |
| Tape | Puts in a tape, stopped. `(no tape)` takes it out |
| PLAY | Presses PLAY, or STOP. It shows how far the tape has gone |
| Rewind | Back to the start, stopped |
| Cartridge | Plugs one in, and powers on. `(no cartridge)` takes it out |

Then close the menu, and use BASIC as in part 1 : `DIRECTORY`, `DLOAD "NAME"`, `LOAD "",1,1`.

### When a program asks for another disk

- **From the menu** : F12, Unit 8, choose the disk, F12. The program is still running.
- **With F11** : if the disks' folder has a `.lst` file with their names, a line each, F11 puts in
  the next one, and Shift and F11 the one before. F12 shows which is in.

### Settings

| Line | |
| --- | --- |
| Video | PAL or NTSC. Closing the menu then powers on |
| Memory | With or without the Hannes 256K. The same |
| Speed | Normal ; turbo CPU ; or unlimited (below) |
| Keypad | Numbers, or joystick 1 or 2 |
| Reset | The reset button : the memory is kept |
| Power on | Off and on again |

**Turbo CPU** runs the 7501 as fast as there is time for, about 10 MHz on the board, with the screen,
sound and timers at their real speed. It is good for BASIC and for anything that makes you wait. Games
that time themselves by counting cycles run too fast, and colour effects timed that way are wrong :
use normal for those. It goes back to normal by itself for tapes and fast loaders. **Unlimited** speeds up
everything, the sound and the clock too. (`-turbo` and `-noturbo` on the command line.)

The settings, the disks in the units and the folder are kept in `C264.CFG` on the SD card, for the next
time. The tape and cartridge aren't. Options on the command line are used instead of them, and
`-nosettings` ignores them. Delete the file to go back to the defaults.
