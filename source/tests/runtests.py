# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      runtests.py
#       Purpose :   Tests the PC version : it needs its ROMs, and for "programs", the disks
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 runtests.py [name ...]      all of them, or those named
#
#       machine     starting, the clock, the 256K, the joysticks, the sound, and the turbo CPU
#       disks       saving, copying, deleting and listing, in a directory and each kind of image
#       relative    relative files, in the same, looked at afterwards as the disks' format says
#       programs    games, demos, tapes and cartridges, each to a picture it should have
#       control     control.py's commands, the keys, and the debugger
#       menu        the menu, and the settings
#
#       "make emulator" first. The programs are in disks/. They run flat out, with no window and no sound, all at once.
#       A picture is known by its checksum : these are what the emulator before this one, of 15th December 2026, drew,
#       every pixel the same but for the palette.
#

import concurrent.futures, os, socket, struct, subprocess, sys, tempfile, time, wave, zlib

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "source", "scripts"))
import control

PROGRAM = os.path.join(ROOT, "build", "plus4")
DISKS = os.path.join(ROOT, "disks")
QUIET = dict(os.environ, SDL_VIDEODRIVER = "dummy", SDL_AUDIODRIVER = "dummy")
PROGRAMS = [                                                                    # What, frames, its picture
    ("demos/Nyan Cat.prg", 2500, 0xF91E435A),
    ("demos/Neon Nights HFLI.prg", 2500, 0xDCFE2415),
    ("demos/Rockstar Ate My Border.prg", 3000, 0xCEAC4D5B),
    ("demos/Raster Madness.prg", 2500, 0xAE0A5C21),
    ("games/Arkanoid Plus4.prg", 2500, 0x75DAD6BC),
    ("games/Bruce Lee Anniversary Edition.prg", 2500, 0xD970FC73),
    ("games/Donkey Kong.prg", 2500, 0x77FC3468),
    ("games/Death Sector.d64", 3500, 0x5FA3743E),
    ("games/Alpharay (IEC).d81", 4000, 0xB49B86FA),
    ("demos/Rocket Science (Side A).d64", 4000, 0x453901B6),
    ("demos/Plus 4 FLI.d64", 3000, 0x6E3EC1FA),
    ("256k/Dream World.d64", 4000, 0x836C01AB),
    ("256k/Taurin.d64", 3000, 0x8E6AFB65),
    ("tapes/Mazy.tap", 4000, 0xF95A14BA),
    ("tapes/Uwol.tap", 4000, 0x9781F0A8),
    ("cartridges/SpeedScript V3.5.rom", 1000, 0x746CA2B9),
    ("cartridges/Demon Attack (Low ROM).crt", 1500, 0x313946ED),
    ("cartridges/Diag264 (PAL).bin", 2000, 0x85431FBA),
]
HELLO = bytes([1, 16, 14, 16, 10, 0, 0x99, 0x22]) + b"%s" + bytes([0x22, 0, 0, 0])  # 10 PRINT"...", at $1001
failed = 0

def Check(what, right, seen = ""):
    global failed
    print("{0:<62} : {1}".format(what, "right" if right else "WRONG " + str(seen)), flush = True)
    failed += not right

#
#       Run it for some frames : its memory, and the text on the screen ($0C00).
#
def RunIt(options, frames = 600, storage = None):
    with tempfile.TemporaryDirectory() as tmp:
        dump = os.path.join(tmp, "memory")
        subprocess.run([PROGRAM, "-storage", storage or tmp, "-headless", "-noconfig", "-speed", "0", "-frames", str(frames),
                        "-dump", dump, *options], env = QUIET, stdout = subprocess.DEVNULL, stderr = subprocess.DEVNULL, timeout = 60)
        memory = open(dump, "rb").read()
    def Character(c):
        c &= 0x7F
        return chr(c + 0x40) if c < 0x20 else chr(c) if c < 0x40 else chr(c + 0x20) if c < 0x60 else "."
    return memory, ["".join(Character(c) for c in memory[0xC00 + r * 40:0xC28 + r * 40]).rstrip() for r in range(25)]

def Jiffies(memory): return memory[0xA3] * 65536 + memory[0xA4] * 256 + memory[0xA5]

#
#       A routine for the 256K : it stores the bank's number + 65 at $2000 and $5000 in each of its four banks, first with
#       the banks from $1000 and then from $4000, and reads them back to the screen.
#
BANKS = [0x78, 0xA2, 3, 0x8E, 0x16, 0xFD, 0x8A, 0x18, 0x69, 1, 0x8D, 0, 0x20, 0x8D, 0, 0x50, 0xCA, 0x10, 0xF0,
         0xA2, 3, 0x8E, 0x16, 0xFD, 0xAD, 0, 0x20, 0x9D, 0, 0x0C, 0xAD, 0, 0x50, 0x9D, 4, 0x0C, 0xCA, 0x10, 0xEE,
         0xA2, 0x83, 0x8E, 0x16, 0xFD, 0xAD, 0, 0x20, 0x9D, 0x88, 0x0B, 0xAD, 0, 0x50, 0x9D, 0x8C, 0x0B, 0xCA, 0x30, 0xEE,
         0xA9, 0xFF, 0x8D, 0x16, 0xFD, 0x58, 0x60]

def Machine():
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        for standard, rate in (("-ntsc", 1.0), ("-pal", 1.2)):                  # The clock counts 60 a second in both
            a, b = pool.submit(RunIt, [standard], 600), pool.submit(RunIt, [standard], 1200)
            screen = a.result()[1]
            Check("Starts, " + standard, " COMMODORE BASIC V3.5 60671 BYTES FREE" in screen and "READY." in screen, screen)
            seen = (Jiffies(b.result()[0]) - Jiffies(a.result()[0])) / 600
            Check("The clock, " + standard, abs(seen - rate) < 0.01, seen)
        lines = ["{0} DATA {1}".format(100 + i, ",".join(str(b) for b in BANKS[i:i+16])) for i in range(0, len(BANKS), 16)]
        lines += ["10 FOR I=0 TO {0}:READ A:POKE 1630+I,A:NEXT".format(len(BANKS) - 1), "20 PRINT CHR$(147);:SYS 1630", "RUN", ""]
        screen = RunIt(["-type", "\\n".join(lines)], 1800)[1]
        Check("The 256K's banks, from $1000 and $4000", "ABCDABCDDDDDABCD" in screen, screen[0])
        screen = RunIt(["-64k", "-type", "POKE 64790,42:POKE 64784,255\\nPRINT PEEK(64790)\\n"])[1]
        Check("Without it, $FD16 is the user port", " 255" in screen, screen)
        with tempfile.TemporaryDirectory() as tmp:
            for standard, wanted in (("-ntsc", 501.6), ("-pal", 497.1)):
                name = os.path.join(tmp, "sound.wav")
                RunIt([standard, "-wav", name, "-type", "VOL 8:SOUND 1,800,600\\n"], 400)
                w = wave.open(name)
                data = struct.unpack("<{0}h".format(w.getnframes()), w.readframes(w.getnframes()))
                data = data[len(data) // 2:len(data) // 2 + w.getframerate()]   # A second, which crosses 0 twice a wave
                seen = sum(1 for i in range(1, len(data)) if (data[i - 1] < 0) != (data[i] < 0)) / 2
                Check("SOUND 1,800 is {0}Hz, {1}".format(wanted, standard), abs(seen - wanted) < 2, seen)
        count = '10 TI$="000000":A=0\\n20 A=A+1:IF TI<300 THEN 20\\n30 PRINT "N";A\\nRUN\\n'
        results = [pool.submit(RunIt, o + ["-type", count], 1200) for o in ([], ["-turbo"])]
        done = [int(([l for l in r.result()[1] if l.startswith("N")] or ["N0"])[0][1:]) for r in results]
        Check("The turbo CPU does 8 times as much or more", done[0] > 0 and done[1] >= 8 * done[0], done)
        a, b = pool.submit(RunIt, ["-turbo"], 600), pool.submit(RunIt, ["-turbo"], 1200)
        Check("and the clock is as it was", abs((Jiffies(b.result()[0]) - Jiffies(a.result()[0])) / 600 - 1.2) < 0.01)

DISKTEST = '10 PRINT "HELLO"\\nDSAVE "ONE"\\nNEW\\n10 OPEN 2,8,2,"SEQF,S,W":FOR I=1 TO 300\\n20 PRINT#2,I:NEXT:CLOSE 2\\nRUN\\n' \
           'COPY "ONE" TO "TWO"\\nSCRATCH "ONE"\\nY\\nSCNCLR:DLOAD "TWO"\\nRUN\\nDIRECTORY\\nPRINT DS$\\n'

def OneDisk(kind, size):                                                        # An image starts as zeros, for HEADER
    with tempfile.TemporaryDirectory() as tmp:
        text = DISKTEST
        if size > 0:
            open(os.path.join(tmp, "test." + kind), "wb").write(bytes(size))
            text = 'HEADER "TEST",D0,I01\\nY\\n' + text
        else: os.mkdir(os.path.join(tmp, "test"))
        return RunIt(["-8", "test" if size == 0 else "test." + kind, "-type", text], 2500, tmp)[1]

def Disks():
    kinds = (("directory", 0), ("d64", 174848), ("d71", 349696), ("d81", 819200))
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        for (kind, _), screen in zip(kinds, pool.map(lambda k: OneDisk(*k), kinds)):
            Check("Disk commands : " + kind, "HELLO" in screen and any('"TWO"' in l for l in screen) and
                  any('7    "SEQF"' in l for l in screen) and not any('"ONE"' in l for l in screen) and "00, OK,00,00" in screen, screen)

def SideSectors(image, kind):
    """Read a relative file as the disk's format says, using nothing of the emulator's : its records, and what is wrong."""
    def Sectors(t): return 40 if kind == "d81" else [21, 19, 18, 17][sum((t - 1) % 35 + 1 > n for n in (17, 24, 30))]
    def Sector(t, s): at = (sum(Sectors(n) for n in range(1, t)) + s) * 256;return image[at:at + 256]
    wrong, used = [], set()
    def Use(t, s):
        if (t, s) in used: wrong.append("{0},{1} is used twice".format(t, s))
        used.add((t, s));return Sector(t, s)
    entry = None
    t, s = (40, 3) if kind == "d81" else (18, 1)
    while t:
        d = Sector(t, s)
        for i in range(0, 256, 32):
            if d[i + 2] == 0x84 and d[i + 5:i + 9] == b"DATA": entry = d[i:i + 32]
        t, s = d[0], d[1]
    if entry is None: return [], ["no closed REL file"]
    length = entry[0x17]
    chain, data, at = [], b"", (entry[3], entry[4])
    while at[0]:
        d = Use(*at);chain.append(at);at = (d[0], d[1])
        data += d[2:] if d[0] else d[2:d[1] + 1]
    t, s = entry[0x15], entry[0x16]
    groups = None
    if kind == "d81":
        d = Use(t, s)
        if d[2] != 0xFE: wrong.append("no super side sector")
        groups = [(d[i], d[i + 1]) for i in range(3, 255, 2) if d[i]]
        t, s = d[0], d[1]
    sides, found = [], []
    while t:
        d = Use(t, s);sides.append((t, s, d))
        end = 256 if d[0] else d[1] + 1
        found += [(d[i], d[i + 1]) for i in range(16, end, 2)]
        t, s = d[0], d[1]
    if found != chain: wrong.append("the side sectors have {0} sectors, and the chain {1}".format(len(found), len(chain)))
    for n, (t, s, d) in enumerate(sides):
        group = [x[:2] for x in sides[n - n % 6:n - n % 6 + 6]]
        if d[2] != n % 6 or d[3] != length: wrong.append("side sector {0}'s number or length".format(n))
        if [(d[i], d[i + 1]) for i in range(4, 16, 2) if d[i]] != group: wrong.append("side sector {0}'s group".format(n))
    if groups is not None and groups != [x[:2] for x in sides[::6]]: wrong.append("the groups")
    if entry[30] + entry[31] * 256 != len(used): wrong.append("the size : {0}, not {1}".format(entry[30] + entry[31] * 256, len(used)))
    for t, s in used:                                                           # Is each marked as used ?
        if kind == "d81": m = Sector(40, 1 if t <= 40 else 2);i = 0x11 + 6 * ((t - 1) % 40)
        elif t <= 35: m = Sector(18, 0);i = 5 + 4 * (t - 1)
        else: m = Sector(53, 0);i = 3 * (t - 36)
        if m[i + s // 8] >> (s & 7) & 1: wrong.append("{0},{1} is free in the map".format(t, s))
    if kind == "d81": free, all = sum(Sector(40, n)[0x10 + 6 * i] for n in (1, 2) for i in range(40) if (n, i) != (1, 39)), 79 * 40
    else:
        m = Sector(18, 0)
        free, all = sum(m[4 + 4 * i] for i in range(35) if i != 17), 664
        if kind == "d71": free, all = free + sum(m[0xDD + i] for i in range(35) if i != 17), 1328
    if free + len(used) != all: wrong.append("{0} sectors are lost".format(all - free - len(used)))
    return [data[i:i + length] for i in range(0, len(data) - length + 1, length)], wrong

def OneRelative(kind, size, length, order):
    """BASIC makes a file, writes these records in this order, reads them backwards, and changes part of one."""
    with tempfile.TemporaryDirectory() as tmp:
        if size: open(os.path.join(tmp, "disk." + kind), "wb").write(bytes(size))
        where = ["-8", "disk." + kind] if size else []
        last, middle = max(order), order[1]
        def Go(n, at = 1): return "N={0}:P={1}:GOSUB90".format(n, at)
        lines = ["1 DATA " + ",".join(str(n) for n in order),
                 "2 OPEN15,8,15" + (':PRINT#15,"N:TEST,AB"' if size else ""),
                 '3 OPEN2,8,2,"DATA,L,"+CHR$({0})'.format(length),
                 '4 P=1:FORI=1TO{0}:READN:GOSUB90:PRINT#2,"REC"N:NEXT'.format(len(order)),
                 '5 {0}:PRINT#2,"PART"'.format(Go(middle, 11)),
                 '6 CLOSE2:OPEN2,8,2,"DATA"',
                 "7 {0}:INPUT#2,A$:PRINTA$".format(Go(order[2])),
                 "8 {0}:INPUT#2,A$:PRINTA$".format(Go(last)),
                 "9 {0}:INPUT#2,A$:PRINTA$;".format(Go(middle, 11)),
                 "10 {0}:INPUT#15,A,B$:PRINTA;B$".format(Go(60000)),
                 "11 {0}:INPUT#15,A:PRINTA".format(Go(1, length + 1)),
                 "12 CLOSE2:CLOSE15:END",
                 '90 H=INT(N/256):PRINT#15,"P"CHR$(98)CHR$(N-H*256)CHR$(H)CHR$(P):RETURN']
        typed = "".join(l + "\\n" for l in lines) + "SCNCLR:RUN\\n"
        _, screen = RunIt(where + ["-type", typed], 9000, tmp)
        fits = max(order) * length / 254 * 2.1 < (size or 9999999) // 256
        typed = 'OPEN15,8,15,"C:COPY=DATA"\\nINPUT#15,A\\n' if not fits else \
                'OPEN15,8,15,"C:COPY=DATA"\\nPRINT#15,"S:DATA"\\nPRINT#15,"R:DATA=COPY"\\nCLOSE15\\n'
        copied = "".join(RunIt(where + ["-type", typed + "SCNCLR:PRINTDS\\nDIRECTORY\\n"], 4000, tmp)[1]) # Copied, and the copy is looked at
        name = "disk." + kind if size else "data.rel"
        path = os.path.join(tmp, name)
        content = open(path, "rb").read() if os.path.exists(path) else b""
        if size: records, wrong = SideSectors(content, kind)
        else: records, wrong = [content[i:i + length] for i in range(1, len(content), length)], [] if content[:1] == bytes([length]) else ["its length"]
        for n in order:
            want = b"REC " + str(n).encode() + b" \r"
            if n == middle: want = want.ljust(10, b"\0") + b"PART\r"
            if len(records) < n or records[n - 1] != want.ljust(length, b"\0"): wrong.append("record {0} : {1}".format(n, records[n - 1:n]))
        empty = b"\xff".ljust(length, b"\0")
        others = [n for n in range(1, len(records) + 1) if n not in order and records[n - 1] != empty]
        if others: wrong.append("records {0} aren't empty".format(others[:5]))
        if not fits and '"COPY"' in copied: wrong.append("half a copy was left")
        if copied.count('"DATA"') != 1: wrong.append("the directory : " + copied)
        return screen, wrong, order

def Relative():
    kinds = (("directory", 0, 50, (300, 1, 150, 299, 5, 6)), ("d64", 174848, 50, (300, 1, 150, 299, 5, 6)), ("d64", 174848, 254, (600, 3, 121, 599)),
             ("d71", 349696, 127, (1400, 2, 700, 1399)), ("d81", 819200, 200, (3000, 7, 2000, 2999)), ("d81", 819200, 33, (40, 2, 8, 41)))
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        for (kind, _, length, _), (screen, wrong, order) in zip(kinds, pool.map(lambda k: OneRelative(*k), kinds)):
            what = "Relative files : {0}, records of {1}".format(kind, length)
            Check(what + ", what was written", not wrong, wrong)
            text = [l.strip() for l in screen if l.strip()]
            seen = [i for i, l in enumerate(text) if l == "REC {0}".format(order[2])]
            Check(what + ", what was read", bool(seen) and text[seen[0] + 1:seen[0] + 4] == ["REC {0}".format(max(order)), "PART 50 RECORD NOT PRESENT", "51"], text)

def Picture(name, frames):
    with tempfile.TemporaryDirectory() as tmp:
        picture = os.path.join(tmp, "picture")
        subprocess.run([PROGRAM, "-storage", DISKS, "-headless", "-noconfig", "-speed", "0", "-frames", str(frames), "-screenshot",
                        picture, "-load", name], env = QUIET, stdout = subprocess.DEVNULL, stderr = subprocess.DEVNULL, timeout = 60)
        return zlib.crc32(open(picture, "rb").read()) if os.path.exists(picture) else 0

def Programs():
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        for (name, _, wanted), seen in zip(PROGRAMS, pool.map(lambda p: Picture(p[0], p[1]), PROGRAMS)):
            Check(name, seen == wanted, "{0:08X}".format(seen))

class Emulator:                                                                 # One running, and its link
    def __init__(self, storage, *options):
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            port = str(s.getsockname()[1])
        self.program = subprocess.Popen([PROGRAM, "-storage", storage, "-headless", "-control", port, "-speed", "0", *options],
                                        env = QUIET, stdout = subprocess.DEVNULL, stderr = subprocess.DEVNULL)
        time.sleep(0.5)
        self.link = control.Link("tcp:127.0.0.1:" + port)
        self.c = control.Controller(self.link)
        self.Ready()

    def Ready(self):                                                            # Whatever was to be typed has been
        self.c.WaitTyping()
        self.Frames(120)

    def Frames(self, count):
        self.link.Command("RUN", "{0:X}".format(count))
        control.WaitFrames(self.link, 30)
        self.link.Command("RESUME")

    def Keys(self, *names):                                                     # At the machine's pace, if it is running
        for name in names: control.PressKeys(self.link, name, 0.05);time.sleep(0.03)

    def Type(self, text):
        self.c.Type(text)
        self.Ready()

    def Close(self):
        self.link.Close()
        self.program.terminate()
        self.program.wait()

def Files(tmp, e):
    c = e.c
    data = bytes(i * 7 & 0xFF for i in range(10000))
    c.storage.MakeDirectory("sub")
    c.storage.WriteAll("sub/a file.bin", data)
    c.storage.Rename("sub/a file.bin", "sub/b.bin")
    Check("Files", c.storage.ReadAll("sub/b.bin") == data and c.storage.List("sub") == [("b.bin", False, 10000)])
    c.storage.Delete("sub/b.bin");c.storage.Delete("sub")
    Check("and deleting them", not os.path.exists(os.path.join(tmp, "sub")))
    for kind in ("d64", "d71", "d81"):
        e.link.Command("NEWDISK", control.Name("new." + kind), control.Name("MADE HERE"), control.Name("X1"))
        c.Mount(9, "new." + kind)
        e.Type('scnclr\n10 print"on disk"\ndsave"prog",u9\nnew\ndload"prog",u9\nrun\ndirectory u9\n')
        screen = c.Screen()
        Check("A new " + kind, "ON DISK" in screen and any('"MADE HERE       " X1' in l for l in screen) and c.Disk(9).endswith("new." + kind), screen)

def Debugger(e):
    c = e.c
    c.Poke(0x2000, bytes([0xEE, 0, 0x0C, 0x60]))                                # inc $c00 : rts
    e.link.Command("BREAK", "2000")
    c.Type("scnclr:sys 8192\n")
    c.WaitStopped()
    before, was = c.Peek(0x0C00)[0], c.Registers()
    e.Keys("f7")
    Check("A breakpoint, and F7 steps", was["PC"] == 0x2000 and c.Registers()["PC"] == 0x2003 and c.Peek(0x0C00)[0] == before + 1, was)
    e.link.Command("SETREG", "A", "5A")
    Check("Changing a register", c.Registers()["A"] == 0x5A)
    e.link.Command("BREAK")
    e.Keys("f5")
    e.Ready()
    Check("F5 runs it", e.link.Command("STATUS").split()[4] == "0")
    e.Keys("scroll")
    Check("Scroll Lock stops it", e.link.Command("STATUS").split()[4] == "1")
    e.Keys("esc")
    Check("and Escape runs it", e.link.Command("STATUS").split()[4] == "0")
    c.Poke(0xE000, b"\x12", True)
    Check("RAM under the ROM", c.Peek(0xE000, 1, True) == b"\x12" and c.Peek(0xE000) != b"\x12")
    c.Poke(0xFF19, b"\x32")                                                     # A red border, through the I/O
    e.Frames(5)
    rows = control.Picture(e.link)
    Check("The TED changed, and a picture", len(rows) == 720 and all(len(r) == 3840 for r in rows) and rows[5][0] > rows[5][1] + 40, rows[5][:3])

def Keyboard(e):
    e.link.Command("SPEED", "1")
    e.link.Command("POWER")
    e.Frames(150)
    e.Keys(*"scnclr", "return", *"print", "space", *"6]7", "return")
    Check("The PC's keys", " 42" in e.c.Screen(), e.c.Screen())
    e.link.Command("SPEED", "0")
    for port, bits, wanted in ((1, 17, "J 129  0"), (2, 8, "J 0  3"), (1, 10, "J 4  0"), (2, 16, "J 0  128")):
        e.Type('new\n10 a=joy(1)+joy(2):if a=0 then 10\n20 print "J";joy(1);joy(2)\nscnclr:run\n')
        e.link.Command("JOY", port, "{0:X}".format(bits))                       # (It shares its lines with the keys.)
        e.Frames(20)
        Check("Joystick {0} : {1}".format(port, bits), wanted in e.c.Screen(), e.c.Screen())
        e.link.Command("JOY", port, "0")

def Control():
    with tempfile.TemporaryDirectory() as tmp:
        e = Emulator(tmp)
        try:
            e.Type("print 6*7\n")
            Check("Types, and reads the screen", " 42" in e.c.Screen(), e.c.Screen())
            Files(tmp, e);Debugger(e);Keyboard(e)
        finally: e.Close()

def Menu():
    with tempfile.TemporaryDirectory() as tmp:
        def Put(name, data): open(os.path.join(tmp, name), "wb").write(data)
        os.mkdir(os.path.join(tmp, "games"))
        Put("hello.prg", HELLO % b"MENU")
        Put("games/other.prg", HELLO % b"OTHER")
        Put("blank.tap", b"C16-TAPE-RAW" + bytes([1, 1, 0, 0, 100, 0, 0, 0]) + bytes([50] * 100))
        Put("nothing.tap", bytes(100))
        for side in "ab": Put("side " + side + ".d64", bytes(174848))
        Put("swap.lst", b"side a.d64\nside b.d64\n")
        code = bytes([0x4C, 0x0A, 0x80, 0x4C, 0x0A, 0x80, 1, 0x43, 0x42, 0x4D, 0xA9, 0x18, 0x8D, 0, 0x0C, 0x4C, 0x0A, 0x80])
        Put("cart.bin", code.ljust(8192, b"\0"))                                # Its X goes on the screen
        e = Emulator(tmp)
        def Shows(*words): return any(all(w in l for w in words) for l in (e.c.Menu() or [[]])[0])
        def Kept(line):
            name = os.path.join(tmp, "plus4.cfg")
            return os.path.exists(name) and line in open(name).read().split("\n")
        def Go(name):                                                           # Down to a line of the menu
            for _ in range(30):
                lines, row = e.c.Menu()
                if lines[row].strip().startswith(name): return
                e.Keys("down")
        try:
            e.Keys("ctrl+f11")
            Check("Ctrl-F11 opens the menu", Shows("Commodore Plus/4") and Shows("PAL or NTSC", "50Hz"), e.c.Menu())
            e.Keys("ctrl+f11")
            Check("and closes it", e.c.Menu() is None)
            Check("Nothing is kept if nothing was changed", not os.path.exists(os.path.join(tmp, "plus4.cfg")))
            e.Keys("ctrl+f11", "return", "h", "return");e.Ready()
            Check("It starts a program", "MENU" in e.c.Screen(), e.c.Screen())
            e.Keys("ctrl+f11", "return", "home", "return", "o", "return");e.Ready()
            Check("and one in a directory", "OTHER" in e.c.Screen(), e.c.Screen())
            e.Keys("ctrl+f11");Go("Drive 8");e.Keys("return", "s", "s", "return")
            Check("A disk in drive 8", Shows("Drive 8", "side b.d64"), e.c.Menu())
            e.Keys("ctrl+f11")
            Check("and it is kept", Kept("drive8 /side b.d64"))
            e.Keys("ctrl+f11");Go("Drive 8");e.Keys("return", "s", "return", "esc")
            first = e.c.Disk(8)
            e.Keys("ctrl+f11");Go("Drive 8");e.Keys("right", "ctrl+f11");time.sleep(0.1)
            Check("Right, on the drive : the next disk of a swap list", first.endswith("a.d64") and e.c.Disk(8).endswith("b.d64"), first + " " + e.c.Disk(8))
            # (The list opens where the last program was : up from there.)
            e.Keys("ctrl+f11");Go("Tape");e.Keys("return", "down", "return", "n", "return")
            Check("It says if one can't be used", Shows("can't be used"), e.c.Menu())
            e.Keys("b", "return");Go("PLAY");e.Keys("return")
            Check("A tape, and PLAY", Shows("Tape", "blank.tap") and Shows("PLAY", "Pressed"), e.c.Menu())
            Go("Cartridge");e.Keys("return", "down", "return", "c", "return");e.Frames(300)
            Check("A cartridge", e.c.Peek(0x0C00) == b"\x18", e.c.Peek(0x0C00))
            e.Keys("ctrl+f11");Go("Cartridge");e.Keys("return", "home", "return", "esc");e.Ready()
            Check("and taken out", "READY." in e.c.Screen(), e.c.Screen())
            e.Keys("ctrl+f11");Go("PAL");e.Keys("right");Go("Memory");e.Keys("right");Go("Numeric");e.Keys("right", "esc")
            Check("The settings are kept", Kept("hertz 60") and Kept("memory 64") and Kept("keypad 1"))
            e.Keys("ctrl+f12");time.sleep(0.1)
            Check("Ctrl-F12 is the turbo CPU", e.link.Command("TURBO") == "1")
        finally: e.Close()
        e = Emulator(tmp)
        e.Keys("ctrl+f11")
        Check("and used the next time", Shows("PAL or NTSC", "60Hz") and Shows("keypad", "Joystick 1") and Shows("Memory", "64K") , e.c.Menu())
        e.Close()

TESTS = { "machine":Machine, "disks":Disks, "relative":Relative, "programs":Programs, "control":Control, "menu":Menu }

if __name__ == "__main__":
    names = sys.argv[1:] or list(TESTS)
    if len(names) > 1:                                                          # Each on its own, all at once
        running = [subprocess.Popen([sys.executable, os.path.abspath(__file__), n], stdout = subprocess.PIPE, text = True) for n in names]
        for p in running: print(p.communicate()[0], end = "")
        sys.exit(1 if any(p.returncode for p in running) else 0)
    TESTS[names[0]]()
    print("{0} : {1} failed".format(names[0], failed))
    sys.exit(1 if failed else 0)
