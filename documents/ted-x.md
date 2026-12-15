# TED-X : how it works

TED-X is the TED's own modes, twice as wide, from the computer's own memory. One bit doubles them ; the mode, the colours, the addresses, scrolling and the cursor are set with the TED's usual registers. Until a program unlocks it, it is a stock TED.

## 1. Unlocking

Write `$A5` then `$5A` to **`$FF3D`**, the second within 32 fast clock cycles of the first (so with interrupts off) and with no other write to `$FF3D` between. Then `$FD90-$FD9F` are there.

## 2. The registers

Two new ones :

| Address | Name | | What |
| --- | --- | --- | --- |
| `$FD90` | XID | R | Bits 7-4 the version (1) ; the rest 0 : `$10` |
| `$FD91` | XCTRL | R/W | Bit 0 double width ; the rest unused, written and read as 0. It is 0 after a reset |

## 3. The modes

The mode is picked by `$FF06` bits 6 and 5 and `$FF07` bit 4, as it always is. 

With XCTRL bit 0 set it is twice as wide :

| Mode | `FF06:6,5 | `FF07:4 | Stock | Memory | Double width | Memory |
| --- | :-: | :-: | --- | --: | --- | --: |
| Text | 0 0 | 0 | 40 x 25 | 2,000 | 80 x 25 | 4,000 |
| Multicolour text | 0 0 | 1 | 40 x 25, 4 x 8 pixels | 2,000 | 80 x 25, 4 x 8 pixels | 4,000 |
| Extended colour text | 1 0 | 0 | 40 x 25, 64 characters | 2,000 | 80 x 25, 64 characters | 4,000 |
| Bitmap | 0 1 | 0 | 320 x 200, 2 colours in each 8 x 8 | 10,000 | 640 x 200, 2 colours in each 8 x 8 | 20,000 |
| Multicolour bitmap | 0 1 | 1 | 160 x 200, 4 colours | 10,000 | 320 x 200, 4 colours | 20,000 |

## 4. The cursor

This specifies the location of the cursor, slightly changed from the original.

| | Stock | Double width |
| --- | --- | --- |
| Place | Row x 40 + column, 0-999 | Row x 80 + column, 0-1999 |
| `$FF0D` | Bits 7-0 of it | The same |
| `$FF0C` | Bits 1-0 : bits 9-8 of it | Bits **2-0** : bits 10-8 of it |
