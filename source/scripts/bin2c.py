# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      bin2c.py
#       Purpose :   Binary files as C arrays
#       Date :      13th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 bin2c.py <output.c> <name>=<file> ...
#
#       Each file becomes "const uint8_t <name>[]", and "const uint32_t <name>_size".
#
# *******************************************************************************************

import os,sys

lines = ["// Made by bin2c.py : do not edit.","","#include <stdint.h>",""]
for item in sys.argv[2:]:
    name,path = item.split("=",1)
    data = open(path,"rb").read()
    lines.append("// {0} ({1} bytes)".format(os.path.basename(path),len(data)))
    lines.append("const uint8_t {0}[] = {{".format(name))
    # 24 bytes to a line.
    for i in range(0,len(data),24):
        lines.append("    " + ",".join(str(b) for b in data[i:i+24]) + ",")
    lines.append("};")
    lines.append("const uint32_t {0}_size = {1};".format(name,len(data)))
    lines.append("")
open(sys.argv[1],"w").write("\n".join(lines))
