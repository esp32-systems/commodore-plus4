# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      vpl2c.py
#       Purpose :   A VICE palette file (.vpl) as a C table of the TED's 128 colours
#       Date :      13th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 vpl2c.py <palette.vpl> <output.c>
#
#       The TED's colour n is luminance (n >> 4) and hue (n & 15). Each is written as
#       0xRRGGBB.
#
# *******************************************************************************************

import os,sys

colours = []
for line in open(sys.argv[1]):
    # A line is red, green and blue in hex. # starts a comment.
    line = line.split("#")[0].strip()
    if line == "": continue
    r,g,b = [int(x,16) for x in line.split()[:3]]
    colours.append((r << 16) | (g << 8) | b)
if len(colours) != 128:
    sys.exit("vpl2c.py : {0} colours, not 128".format(len(colours)))

out = ["// Made by source/scripts/vpl2c.py from {0} (VICE's data/PLUS4) : do not edit.".format(os.path.basename(sys.argv[1])),
       "","#include <stdint.h>","",
       "const uint32_t tedPalette[128] = {"]
for i in range(0,128,8):
    out.append("    " + ",".join("0x{0:06X}".format(c) for c in colours[i:i + 8]) + ",")
out += ["};",""]
open(sys.argv[2],"w").write("\n".join(out))
