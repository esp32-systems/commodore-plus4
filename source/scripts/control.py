#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      control.py
#       Purpose :   Control the Plus/4 emulator (on the board, or the runtime) from the PC.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       It talks to the control part (components/control) over the board's USB-C port, or the
#       runtime's TCP port (make run ARGS=-control). The board's log is off while it does.
#
#       Files on the storage (SD card) can be listed, copied, renamed and deleted. Programs can be started, disks
#       made and put in, tapes and cartridges too. Text can be typed, keys pressed, the machine reset, paused, and
#       run for some frames, its registers and memory read and changed, and the display saved.
#
#       Run with no arguments, or -h, for the commands. Needs pyserial for the board.
#
# *******************************************************************************************
# *******************************************************************************************

import argparse,os,socket,struct,sys,time,zlib

DEFAULT_PORT = "COM3" if os.name == "nt" else "/dev/ttyACM0"
RUNTIME_PORT = "tcp:localhost:6565"
CHUNK = 4096                                                                    # Bytes a command carries

DRIVES = (8,9,10,11)
MENU_COLUMNS = 44
TYPING = 200                                                                    # Characters sent at once

class ControlError(Exception):
    pass

# *******************************************************************************************
#
#                               The link to the board or runtime
#
# *******************************************************************************************

class Link:
    def __init__(self,port,verbose = False):
        self.verbose = verbose
        self.buffer = b""
        if port.startswith("tcp:"):
            host,number = port[4:].rsplit(":",1)
            try:
                self.socket = socket.create_connection((host,int(number)),timeout = 5)
            except OSError as e:
                raise ControlError("Can't connect to {0} : is the runtime running with -control ? ({1})".format(port,e))
            self.socket.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
            self.serial = None
        else:
            try:
                import serial
            except ImportError:
                raise ControlError("pyserial is needed for the board : pip install pyserial")
            try:
                self.serial = serial.Serial(port,115200,timeout = 0.1)
            except serial.SerialException as e:
                raise ControlError("Can't open {0} ({1})".format(port,e))
            self.socket = None
        self._Start()

    def _Send(self,data):
        if self.socket is not None:
            self.socket.sendall(data)
        else:
            self.serial.write(data)

    def _Receive(self):
        if self.socket is not None:
            self.socket.settimeout(0.1)
            try:
                data = self.socket.recv(65536)
                if data == b"":
                    raise ControlError("The connection was closed")
                return data
            except socket.timeout:
                return b""
        return self.serial.read(max(1,self.serial.in_waiting))

    def _ReadLine(self,timeout):
        end = time.time() + timeout
        while b"\n" not in self.buffer:
            if time.time() > end:
                raise ControlError("No reply")
            self.buffer += self._Receive()
        line,self.buffer = self.buffer.split(b"\n",1)
        return line.decode("latin-1").strip()

    #
    #       Start : HELLO, until it is answered, skipping any log text before it.
    #
    def _Start(self):
        for attempt in range(5):
            self._Send(b"\nHELLO\n")
            end = time.time() + 2
            while time.time() < end:
                try:
                    line = self._ReadLine(end - time.time())
                except ControlError:
                    break
                if line.startswith("OK PLUS4CONTROL"):
                    time.sleep(0.05)                                            # Anything after it : discard.
                    self.buffer = b""
                    self._Receive()
                    return
        raise ControlError("The Plus/4 does not answer : is the emulator running ?")

    #
    #       Send a command, return the reply after OK (or raise its error).
    #
    def Command(self,*words,timeout = 10):
        text = " ".join(str(w) for w in words)
        if self.verbose:
            print(">",text[:100],file = sys.stderr)
        self._Send(text.encode("latin-1") + b"\n")
        reply = self._ReadLine(timeout)
        if self.verbose:
            print("<",reply[:100],file = sys.stderr)
        if reply.startswith("ERR"):
            raise ControlError("{0} : {1}".format(words[0],reply[4:]))
        if not reply.startswith("OK"):
            raise ControlError("{0} : strange reply {1}".format(words[0],reply[:40]))
        return reply[3:]

    def Close(self):
        try:
            self.Command("BYE",timeout = 2)
        except Exception:
            pass
        if self.socket is not None:
            self.socket.close()
        else:
            self.serial.close()

def Hex(data):
    return data.hex().upper() if len(data) > 0 else ""

def Name(name):
    return Hex(name.encode("latin-1"))

# *******************************************************************************************
#
#                                   Files on the storage
#
# *******************************************************************************************

class Storage:
    def __init__(self,link):
        self.link = link

    def List(self,directory = "/"):
        reply = self.link.Command("DIR",Name(directory) or "2F")
        entries = []
        for item in reply.split(",") if reply != "" else []:
            kind,size,name = item.split(":",2)
            name = bytes.fromhex(name).decode("latin-1")
            if name not in (".",".."):
                entries.append((name,kind == "D",int(size,16)))
        return sorted(entries,key = lambda e: (not e[1],e[0].lower()))

    def Read(self,name,offset,count):
        return bytes.fromhex(self.link.Command("READ",Name(name),"{0:X}".format(offset),"{0:X}".format(count)))

    def ReadAll(self,name,progress = None):
        data = b""
        while True:
            part = self.Read(name,len(data),CHUNK)
            data += part
            if progress:
                progress(len(data))
            if len(part) < CHUNK:
                return data

    def Write(self,name,offset,data):
        self.link.Command("WRITE",Name(name),"{0:X}".format(offset),Hex(data))

    def WriteAll(self,name,data,progress = None):
        self.link.Command("CREATE",Name(name))
        for offset in range(0,len(data),CHUNK):
            self.Write(name,offset,data[offset:offset+CHUNK])
            if progress:
                progress(offset + len(data[offset:offset+CHUNK]))

    def Delete(self,name):
        self.link.Command("DELETE",Name(name))

    def Rename(self,old,new):
        self.link.Command("RENAME",Name(old),Name(new))

    def MakeDirectory(self,name):
        self.link.Command("MKDIR",Name(name))

    def Exists(self,name):
        directory,_,leaf = name.rstrip("/").rpartition("/")
        return any(e[0] == leaf for e in self.List(directory or "/"))

    #
    #       Make each directory on the way to a file (a/b/c.imd : a, then a/b).
    #
    def MakePath(self,name):
        parts = name.strip("/").split("/")[:-1]
        for i in range(len(parts)):
            path = "/".join(parts[:i+1])
            if not self.Exists(path):
                self.MakeDirectory(path)

# *******************************************************************************************
#
#                                           Commands
#
# *******************************************************************************************

def Progress(name,total):
    if total < CHUNK * 4 or not sys.stderr.isatty():
        return None
    def show(done):
        print("\r{0} : {1}%".format(name,done * 100 // max(1,total)),end = "",file = sys.stderr)
        if done >= total:
            print(file = sys.stderr)
    return show

class Controller:
    def __init__(self,link):
        self.link = link
        self.storage = Storage(link)

    def Disk(self,drive):                                                       # What is in drive 8 to 11
        return bytes.fromhex(self.link.Command("DISK",DriveNumber(drive))).decode("latin-1")

    def Mount(self,drive,image):
        self.link.Command("MOUNT",DriveNumber(drive),Name(image))

    def Type(self,text,timeout = 60):
        data = text.encode("latin-1")
        for start in range(0,len(data),TYPING):
            self.link.Command("TYPE",Hex(data[start:start+TYPING]))
            self.WaitTyping(timeout)

    def WaitTyping(self,timeout = 60):
        end = time.time() + timeout
        while self.link.Command("STATUS").split()[3] == "1":
            if time.time() > end:
                raise ControlError("Typing took too long")
            time.sleep(0.02)

    def WaitStopped(self,timeout = 60):                                         # At a breakpoint
        end = time.time() + timeout
        while self.link.Command("STATUS").split()[4] == "0":
            if time.time() > end:
                raise ControlError("It hasn't stopped")
            time.sleep(0.02)

    def Registers(self):
        return dict(zip(("PC","A","X","Y","SP","P"),(int(v,16) for v in self.link.Command("REGS").split())))

    def Peek(self,address,count = 1,ram = False):
        data = b""
        while len(data) < count:
            n = min(CHUNK,count - len(data))
            data += bytes.fromhex(self.link.Command("PEEKRAM" if ram else "PEEK","{0:X}".format(address + len(data)),"{0:X}".format(n)))
        return data

    def Poke(self,address,data,ram = False):
        self.link.Command("POKERAM" if ram else "POKE","{0:X}".format(address),Hex(data))

    def Screen(self):                                                           # 25 lines, from the screen's codes
        codes = bytes.fromhex(self.link.Command("SCREEN"))
        def Character(c):
            c &= 0x7F
            return chr(c + 0x40) if c < 0x20 else chr(c) if c < 0x40 else chr(c + 0x20) if c < 0x60 else "."
        return ["".join(Character(c) for c in codes[row * 40:row * 40 + 40]).rstrip() for row in range(25)]

    def Menu(self):                                                             # Its lines, and the row chosen ; None if shut
        reply = self.link.Command("MENU").split()
        if not reply:
            return None
        text = bytes.fromhex(reply[1]).decode("latin-1")
        return [text[i:i + MENU_COLUMNS] for i in range(0,len(text),MENU_COLUMNS)],int(reply[0],16)

def DriveNumber(drive):
    if int(drive) not in DRIVES:
        raise ControlError("The drives are 8 to 11")
    return int(drive) - 8

def Number(text):
    text = text.strip().lower()
    if text.startswith("$"):
        return int(text[1:],16)
    if text.startswith("0x"):
        return int(text[2:],16)
    if text.startswith("#"):
        return int(text[1:])
    return int(text,16)

def WaitFrames(link,timeout):                                                   # Until RUN's frames are done
    end = time.time() + timeout
    while int(link.Command("STATUS").split()[1],16) != 0:
        if time.time() > end:
            raise ControlError("The frames took too long")
        time.sleep(0.02)

#
#       Keys, by name, as their USB codes. SHIFT, CTRL, ALT and WIN are bits of a byte.
#
KEYS = { "return":0x28,"enter":0x28,"esc":0x29,"backspace":0x2A,"tab":0x2B,"space":0x2C,"-":0x2D,"=":0x2E,
         "[":0x2F,"]":0x30,"\\":0x31,";":0x33,"'":0x34,"`":0x35,",":0x36,".":0x37,"/":0x38,"caps":0x39,
         "print":0x46,"scroll":0x47,"pause":0x48,"insert":0x49,"home":0x4A,"pageup":0x4B,"delete":0x4C,
         "end":0x4D,"pagedown":0x4E,"right":0x4F,"left":0x50,"down":0x51,"up":0x52,"0":0x27 }
KEYS.update({ chr(97 + i):4 + i for i in range(26) })
KEYS.update({ chr(49 + i):0x1E + i for i in range(9) })
KEYS.update({ "f{0}".format(i + 1):0x3A + i for i in range(12) })
MODIFIERS = { "ctrl":0x01,"shift":0x02,"alt":0x04,"win":0x08,"rctrl":0x10,"rshift":0x20,"altgr":0x40 }

def PressKeys(link,text,seconds):                                               # Joined with +
    modifiers,codes = 0,[]
    for name in text.lower().split("+"):
        if name in MODIFIERS:
            modifiers |= MODIFIERS[name]
        elif name in KEYS:
            codes.append(KEYS[name])
        else:
            raise ControlError("No key {0} : {1}".format(name," ".join(list(MODIFIERS) + list(KEYS))))
    link.Command("KEYS","{0:X}".format(modifiers),*([Hex(bytes(codes))] if codes else []))
    time.sleep(seconds)
    link.Command("KEYS","0")

#
#       The display, as rows of red, green and blue bytes, and saved as a PNG.
#
def Picture(link):
    rows = []
    for y in range(720):
        reply = link.Command("LINE","{0:X}".format(y))
        if reply == "=":
            rows.append(rows[-1])
        else:
            rows.append(b"".join(bytes.fromhex(reply[i+3:i+9]) * int(reply[i:i+3],16) for i in range(0,len(reply),9)))
    return rows

def SavePNG(name,rows):
    def Chunk(kind,data):
        return struct.pack(">I",len(data)) + kind + data + struct.pack(">I",zlib.crc32(kind + data))
    with open(name,"wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + Chunk(b"IHDR",struct.pack(">IIBBBBB",len(rows[0]) // 3,len(rows),8,2,0,0,0)))
        f.write(Chunk(b"IDAT",zlib.compress(b"".join(b"\0" + r for r in rows))) + Chunk(b"IEND",b""))


def Stats(link):                                                                # us, the CPU's cycles, us busy, frames, memory
    return [int(v,16) for v in link.Command("STATS").split()]

def Tasks(link):                                                                # name : (core, us since the last time)
    reply = link.Command("TASKS")
    tasks = {}
    for item in reply.split(",") if reply != "" else []:
        name,core,us = item.split(":")
        tasks[name] = (int(core),int(us,16))
    return tasks

def Measure(link,seconds,speed,cores):
    old = int(link.Command("SPEED"),16)
    paused = link.Command("STATUS").split()[0] == "1"
    link.Command("RESUME")
    link.Command("SPEED","{0:X}".format(speed))
    try:
        time.sleep(1)                                                           # (Settle.)
        a = Stats(link);Tasks(link)
        time.sleep(seconds)
        b = Stats(link);tasks = Tasks(link)
    finally:
        link.Command("SPEED","{0:X}".format(old))
        if paused:
            link.Command("PAUSE")
    us,cycles,busy,frames = [b[i] - a[i] for i in range(4)]
    print("{0} for {1:.1f} seconds".format("Flat out" if speed == 0 else "{0} times real speed".format(speed),us / 1e6))
    print("  Frames          : {0:.1f} a second".format(frames * 1e6 / us))
    print("  7501            : {0:.2f}MHz (a real one : 1.1 with the screen on, 1.8 at most)".format(cycles / us))
    print("  The machine     : {0:.1f}% of core 0, and of the rest, control, USB and waiting".format(busy * 100 / us))
    print("  Memory free     : {0}K on the chip".format(b[4] // 1024))
    if not cores:
        return
    if not tasks:
        print("(The PC has no tasks.)")
    for core in (0,1,-1):
        for n in sorted((n for n in tasks if tasks[n][0] == core and tasks[n][1] * 1000 > us),key = lambda n: -tasks[n][1]):
            if n != "main":
                print("  {0:<15} : {1:<14} {2:5.1f}%".format("Core {0}".format(core) if core >= 0 else "Either core",
                      "idle" if n.startswith("IDLE") else n,tasks[n][1] * 100 / us))

def Main():
    parser = argparse.ArgumentParser(description = "Control the Plus/4 emulator, on the board or on the PC.",
        formatter_class = argparse.RawDescriptionHelpFormatter,
        epilog = """commands:
  ls [dir]                      list the storage (SD card)
  get <file> [local]            copy a file from the storage
  put <local> ... [file]        copy a file to the storage (a name ending / : into that
                                directory, so put *.prg games/ copies them all)
  rm <file> ...                 delete files, or empty directories
  mv <old> <new>                rename a file
  mkdir <dir>                   make a directory
  roms [local dir]              put the ROMs in /roms/plus4 (from build/roms/plus4)

  start <file>                  power on, and run a program, disk, tape or cartridge from
                                the storage
  dostart <local>               the same, from this computer (it is copied to run/ first)
  new <image> [name] [id]       make a new disk : .d64, .d71 or .d81
  mount [drive] <image>         put a disk image, or a directory, in drive 8 to 11 (default 8)
  umount [drive]                take it out
  disks                         show what is in each drive
  tape [file]                   put a tape in, or take it out
  play / stop-tape              the datasette's buttons
  cart [file]                   plug in a cartridge, or unplug it

  type <text>                   type text : \\n is RETURN
  key <keys> ...                press keys, one after another. Those joined with + go
                                together (ctrl+f12) ; print is the menu's, scroll the debugger's
  joy <port> [u][d][l][r][f]    hold joystick 1 or 2 (nothing : let go)
  screen                        the text on the screen
  menu                          what the menu shows, if it is open
  shot [local]                  save the display, as a PNG file (default shot.png)

  reset / power                 its reset button / power off and on
  pause / resume                stop and start it
  run <frames>                  run that many frames, then pause
  status                        paused or not, and the frame count
  break [address]               stop in the debugger when the CPU gets there ; none : never
  stop / go / step              the debugger's
  regs [reg=value ...]          show the CPU's registers, or change them
  peek <address> [count]        show memory, as the CPU sees it (peekram : the RAM)
  poke <address> <byte> ...     change memory, and the I/O (pokeram : the RAM)

  turbo [0 or 1]                the turbo CPU
  speed [n]                     show or set the speed : 1-16 times, 0 flat out
  bench [seconds]               run flat out for a time (default 10) : its speed
  cores [seconds] [speed]       what each core is doing (default 10 seconds, real speed)

numbers are hex ($ or 0x may go before them, # for decimal), but for drives, ports, frames,
seconds and speeds.""")
    parser.add_argument("--port",help = "the board's port (default {0}), or tcp:host:port".format(DEFAULT_PORT))
    parser.add_argument("-r","--runtime",action = "store_true",help = "the PC version, at " + RUNTIME_PORT)
    parser.add_argument("-t","--timeout",type = float,default = 60,help = "seconds to wait for run's frames")
    parser.add_argument("-v","--verbose",action = "store_true",help = "show the commands sent")
    parser.add_argument("command",nargs = argparse.REMAINDER)
    args = parser.parse_args()
    if not args.command:
        parser.print_help()
        return 0
    link = Link(args.port or (RUNTIME_PORT if args.runtime else DEFAULT_PORT),args.verbose)
    try:
        Run(link,Controller(link),args.command[0].lower(),args.command[1:],args)
    finally:
        link.Close()
    return 0

def Need(words,low,high,usage):
    if not low <= len(words) <= high:
        raise ControlError("usage : " + usage)

def Put(storage,local,target):
    name = target + os.path.basename(local) if target == "" or target.endswith("/") else target
    data = open(local,"rb").read()
    storage.MakePath(name)
    storage.WriteAll(name,data,Progress(name,len(data)))
    print("{0} : {1} bytes".format(name,len(data)))
    return name

SIMPLE = { "reset":"RESET","power":"POWER","pause":"PAUSE","resume":"RESUME","stop":"STOP","go":"GO","step":"STEP",
           "play":"PLAY 1","stop-tape":"PLAY 0" }

def Run(link,c,command,words,args):
    storage = c.storage
    if command in SIMPLE:
        Need(words,0,0,command)
        link.Command(SIMPLE[command])
        if command == "step":
            Run(link,c,"regs",[],args)
    elif command == "ls":
        Need(words,0,1,"ls [dir]")
        for name,isDirectory,size in storage.List(words[0] if words else "/"):
            print("{0:>10}  {1}".format("<DIR>" if isDirectory else size,name + ("/" if isDirectory else "")))
    elif command == "get":
        Need(words,1,2,"get <file> [local]")
        local = words[1] if len(words) > 1 else os.path.basename(words[0])
        data = storage.ReadAll(words[0])
        open(local,"wb").write(data)
        print("{0} : {1} bytes".format(local,len(data)))
    elif command == "put":
        Need(words,1,9999,"put <local> ... [file or dir/]")
        target,files = "",words
        if len(words) > 1 and (words[-1].endswith("/") or len(words) == 2):
            target,files = words[-1],words[:-1]
        for local in files:
            Put(storage,local,target)
    elif command == "rm":
        Need(words,1,9999,"rm <file> ...")
        for name in words:
            storage.Delete(name)
    elif command == "mv":
        Need(words,2,2,"mv <old> <new>")
        storage.Rename(*words)
    elif command == "mkdir":
        Need(words,1,1,"mkdir <dir>")
        storage.MakePath(words[0] + "/x")
    elif command == "roms":
        Need(words,0,1,"roms [local dir]")
        local = words[0] if words else os.path.join(os.path.dirname(os.path.abspath(__file__)),"..","..","build","roms","plus4")
        for name in sorted(os.listdir(local)):
            if name.endswith(".bin"):
                Put(storage,os.path.join(local,name),"roms/plus4/")
    elif command in ("start","dostart"):
        Need(words,1,1,command + " <file>")
        name = words[0] if command == "start" else Put(storage,words[0],"run/")
        link.Command("START",Name(name))
    elif command == "new":
        Need(words,1,3,"new <image> [name] [id]")
        link.Command("NEWDISK",Name(words[0]),Name((words + ["DISK"])[1].upper()),Name((words + ["","","01"])[2 if len(words) == 3 else -1].upper()))
    elif command == "mount":
        Need(words,1,2,"mount [drive] <image>")
        c.Mount(words[0] if len(words) == 2 else 8,words[-1])
    elif command == "umount":
        Need(words,0,1,"umount [drive]")
        link.Command("UNMOUNT",DriveNumber(words[0] if words else 8))
    elif command == "disks":
        for drive in DRIVES:
            print("{0:>2} : {1}".format(drive,c.Disk(drive)))
    elif command in ("tape","cart"):
        Need(words,0,1,command + " [file]")
        link.Command(command.upper(),*[Name(w) for w in words])
    elif command == "type":
        Need(words,1,999," type <text>")
        c.Type(" ".join(words).replace("\\n","\n"))
    elif command == "key":
        Need(words,1,999,"key <keys> ...")
        for keys in words:
            PressKeys(link,keys,0.1)
            time.sleep(0.1)
    elif command == "joy":
        Need(words,1,2,"joy <port> [u][d][l][r][f]")
        link.Command("JOY",int(words[0]),"{0:X}".format(sum(1 << "udlrf".index(ch) for ch in (words + [""])[1].lower())))
    elif command == "screen":
        print("\n".join(c.Screen()))
    elif command == "menu":
        menu = c.Menu()
        print("It is shut" if menu is None else "\n".join((">" if i == menu[1] else " ") + l for i,l in enumerate(menu[0])))
    elif command == "shot":
        Need(words,0,1,"shot [local]")
        name = words[0] if words else "shot.png"
        SavePNG(name,Picture(link))
        print(name)
    elif command == "run":
        Need(words,1,1,"run <frames>")
        link.Command("RUN","{0:X}".format(int(words[0])))
        WaitFrames(link,args.timeout)
    elif command == "status":
        paused,left,frames,typing,stopped,starting = link.Command("STATUS").split()
        print("{0}, {1} frames run".format("In the debugger" if stopped == "1" else "Paused" if paused == "1" else "Running",int(frames,16)))
    elif command == "break":
        Need(words,0,1,"break [address]")
        link.Command("BREAK",*["{0:X}".format(Number(w)) for w in words])
    elif command == "regs":
        for word in words:
            name,_,value = word.partition("=")
            link.Command("SETREG",name.upper(),"{0:X}".format(Number(value)))
        r = c.Registers()
        print("  ".join("{0} {1:0{2}X}".format(n,r[n],4 if n == "PC" else 2) for n in r))
    elif command in ("peek","peekram"):
        Need(words,1,2,command + " <address> [count]")
        address = Number(words[0])
        data = c.Peek(address,Number(words[1]) if len(words) > 1 else 0x80,command == "peekram")
        for i in range(0,len(data),16):
            row = data[i:i+16]
            print("{0:04X}  {1:<48} {2}".format((address + i) & 0xFFFF," ".join("{0:02X}".format(b) for b in row),
                  "".join(chr(b) if 32 <= b < 127 else "." for b in row)))
    elif command in ("poke","pokeram"):
        Need(words,2,999,command + " <address> <byte> ...")
        c.Poke(Number(words[0]),bytes(Number(w) for w in words[1:]),command == "pokeram")
    elif command == "turbo":
        Need(words,0,1,"turbo [0 or 1]")
        print("On" if link.Command("TURBO",*words) == "1" else "Off")
    elif command == "speed":
        Need(words,0,1,"speed [n]")
        speed = int(link.Command("SPEED",*["{0:X}".format(int(w)) for w in words]),16)
        print("Flat out" if speed == 0 else "{0} times real speed".format(speed))
    elif command == "bench":
        Need(words,0,1,"bench [seconds]")
        Measure(link,float(words[0]) if words else 10,0,False)
    elif command == "cores":
        Need(words,0,2,"cores [seconds] [speed]")
        Measure(link,float(words[0]) if words else 10,int(words[1]) if len(words) > 1 else 1,True)
    else:
        raise ControlError("No command {0} : run with no arguments for the list".format(command))

if __name__ == "__main__":
    try:
        sys.exit(Main())
    except (ControlError,OSError,ValueError) as e:
        print("control.py :",e,file = sys.stderr)
        sys.exit(1)
