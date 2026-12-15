# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      harte.py
#       Purpose :   Downloads Tom Harte's NMOS 6502 single step tests, in a form the
#                   harness reads quickly
#       Date :      13th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 harte.py <directory>
#
#       For each opcode not already there : fetches 6502/v1/<xx>.json from
#       github.com/SingleStepTests/65x02, writes <directory>/<xx>.bin, and drops the JSON.
#       The JAM opcodes are left out (they stop the CPU).
#
#       Each test : name length, name ; the initial state ; the final state ; the cycles
#       (16 bit). A state : PC (16 bit), S, A, X, Y, P, the count of bytes (16 bit), then
#       each as address (16 bit) and value. Little endian.
#
# *******************************************************************************************

import json,os,struct,sys,urllib.request

# One file for each opcode.
URL = "https://raw.githubusercontent.com/SingleStepTests/65x02/main/6502/v1/{0:02x}.json"
JAMS = [0x02,0x12,0x22,0x32,0x42,0x52,0x62,0x72,0x92,0xB2,0xD2,0xF2]

def state(s):
    # The registers, then each byte of memory that matters.
    out = struct.pack("<HBBBBBH",s["pc"],s["s"],s["a"],s["x"],s["y"],s["p"],len(s["ram"]))
    for address,value in s["ram"]:
        out += struct.pack("<HB",address,value)
    return out

directory = sys.argv[1]
os.makedirs(directory,exist_ok = True)
for opcode in range(256):
    target = os.path.join(directory,"{0:02x}.bin".format(opcode))
    # What is there from last time isn't fetched again.
    if opcode in JAMS or os.path.exists(target):
        continue
    sys.stdout.write("\rTom Harte's tests : {0:02x}".format(opcode));sys.stdout.flush()
    tests = json.loads(urllib.request.urlopen(URL.format(opcode),timeout = 120).read())
    data = bytearray()
    for t in tests:
        name = t["name"].encode()[:63]
        data += bytes([len(name)]) + name + state(t["initial"]) + state(t["final"]) + struct.pack("<H",len(t["cycles"]))
    # Written under another name first, so one that was interrupted isn't taken as done.
    open(target + ".partial","wb").write(data)
    os.rename(target + ".partial",target)
print("\rTom Harte's tests : all there")
