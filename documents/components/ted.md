# `ted` : the TED (7360)

The TED's registers, timers, interrupts, keyboard latch, picture and sound, a raster
line at a time. Checked against VICE's `ted.c`, `ted-mem.c`, `ted-fetch.c`,
`ted-timer.c`, `ted-draw.c` and `ted-sound.c`.

## How the machine uses it

For each raster line :

1. `TEDStartLine()` sets the raster interrupt if this is its line, fetches the next row's
   attributes or the row's characters if this is a bad line, and says how many CPU
   cycles the line has.
2. The machine runs the CPU for them. Register reads and writes are given how far into
   the line they are, in fast clock cycles (0-113) : for the timers, `$FF1E`, the sound,
   and writes that change the picture part way along a line.
3. `TEDEndLine()` counts the timers and the sound on, draws the line, and moves to the
   next.

`ted.frameDone` is set at vertical sync. The machine provides `MCHVideoMemory()` (what
the TED fetches), `MCHKeyboard()` (`$FF08` written) and `MCHUpdateIRQ()` (its IRQ output
has changed). `TEDSoundSource()` is the platform's sound source.

## Timing

| | NTSC | PAL |
| --- | --- | --- |
| Fast clock | 1,789,772 Hz | 1,773,447 Hz |
| Lines | 262 | 312 |
| Vertical sync | line 229 | line 257 |
| Frames a second | 59.92 | 49.86 |

A line is 114 fast clock cycles. The CPU's share :

| | Double clock | Single clock (`$FF13` bit 1) |
| --- | --- | --- |
| Lines 0-203, display on | 65 (every other cycle from 4 to 100 is the TED's) | 57 |
| The other lines | 109 (5 refresh cycles) | 57 |
| A bad line | 22 (the TED takes 86 from cycle 4) | 14 |

A frame ends at vertical sync, or if that never comes (the raster has been moved past
it) 40 lines after it should have, as a TV would. Lines are placed on the display by the
count from vertical sync, so a program that moves the raster doesn't move the picture.
The raster can be written ; set past the frame's end it counts on to 511.

## Rows

On lines 0-203 of a frame that began with the display on (`$FF06` bit 4 at line 0) :

- a line whose low 3 bits equal the vertical scroll fetches the next row's attributes,
  which are used from the next line ;
- the line after it fetches the row's characters, and starts a row if none is shown.

Where rows are fetched (`$FF1A`/`$FF1B`, which can be written) moves on 40 at the end of
a row's 7th line, and the row shown at the end of its 8th. So a fetch forced part way
through a row by changing the scroll (FLI) fetches the same row again, from the video
matrix (`$FF14`) as it is then, and the row's line count carries on.

## Registers

As VICE has them : unused bits read as 1, `$FF09`'s flags (raster 1, timer 1 3, timer 2
4, timer 3 6, any 7), `$FF0A`'s enables (and raster bit 8), `$FF1C`/`$FF1D` the raster,
`$FF1E` the beam's position across, `$FF1F` the flash counter and the row's line.

The timers count at half the fast clock, 57 a line. Writing a low byte stops a timer ;
writing the high byte starts it. Timer 1 reloads from the value written ; timers 2 and
3 run on from `$FFFF`.

## The picture

240 lines are shown : 16 before raster line 0 and 224 from it, so the picture (lines 4
to 203) has the same border above and below. Each is three display lines high, and each
pixel three across. The 320 pixels are 960 of the display's 1280, with 53 TED pixels
(159 display pixels) of border each side.

A line is made as colours, a byte a TED pixel, from the registers as they were at the
line's start ; then again from each register written during the line, from where the
beam was then (the picture starts at cycle 15, four pixels a cycle). The line is hashed,
and sent to the display only if it differs from the line in that place last frame.
`TEDRedraw()` sends every line again.

| Mode | `$FF06` bit 6, bit 5 ; `$FF07` bit 4 | Colours |
| --- | --- | --- |
| Text | 0 0 0 | The attribute's (bit 7 flashes) on `$FF15`. 128 characters and their reverse, or 256 (`$FF07` bit 7). The cursor at `$FF0C`/`$FF0D`. |
| Multicolour text | 0 0 1 | Attribute bit 3 : pairs of bits, `$FF15` `$FF16` `$FF17` and the attribute's colour (& `$77`) ; otherwise one colour (& `$77`) |
| Extended colour | 1 0 0 | 64 characters ; the code's top two bits pick the background from `$FF15`-`$FF18` |
| Bitmap | 0 1 0 | 1 bits : luminance attribute bits 0-2, hue character bits 4-7 ; 0 bits : luminance attribute bits 4-6, hue character bits 0-3 |
| Multicolour bitmap | 0 1 1 | 00 `$FF15`, 01 and 10 as bitmap's 1 and 0, 11 `$FF16` |
| Others | | Black |

The character set is at `$FF13` bits 2-7 (bits 3-7 for 256 characters or extended
colour), the bitmap at `$FF12` bits 3-5, from ROM if `$FF12` bit 2 is set ; the video
matrix at `$FF14` bits 3-7, attributes then characters 1K above, from ROM if the CPU has
ROM selected. The cursor and flashing characters show when bit 4 of the frame count is
set. The palette is VICE's `yape-pal.vpl`, made into `ted_palette.c` by
`source/scripts/vpl2c.py`.

## Sound

As VICE's `ted-sound.c` (after Yape) has it :

- Each voice's oscillator is clocked at an eighth of the fast clock. It counts from its
  10 bit value + 1 to `$400`, then its output flips and it starts again : voice 1 is
  `$FF0E` and `$FF12` bits 0-1, voice 2 `$FF0F` and `$FF10` bits 0-1. So a voice's
  frequency is the fast clock / 16 / (1024 - (value + 1)). `$3FE` holds the output
  high.
- `$FF11` : bits 0-3 the volume (8 and over are 8), bit 4 voice 1 on, bit 5 voice 2 on,
  bit 6 voice 2 is noise (when bit 5 is clear), bit 7 both outputs held high, so the
  volume is a 4 bit D/A for samples.
- The noise is an 8 bit shift register clocked each time voice 2 flips.
- The levels for one voice high, and for both, are Yape's measured table.

The sound is made as the emulation runs, at the end of each line and at each write to a
sound register. Each sample (at the platform's rate) is the average of the oscillator
ticks in it, with the DC taken out, into a ring the platform's sound task empties.
