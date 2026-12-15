#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#		Name :		control.py
#		Purpose :	Control the emulator, on the board or the PC, from the PC
#		Date :		15th December 2026
#		Author :	Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#		It talks to library/ui/src/control.c, which lists the commands sent, over the board's
#		USB-C port, or with -p the PC version's TCP port (build/c264 -control). The board's log
#		is off while it does, and only one program can have the port : stop "make serial" first.
#
#		Run it with no arguments for what it can do. Another program can import it, and use
#		Emulator. The board needs pyserial.
#
# *******************************************************************************************
# *******************************************************************************************

import argparse,os,re,socket,struct,sys,time,zlib

BOARD = "COM3" if os.name == "nt" else "/dev/ttyACM0"
PC = "tcp:127.0.0.1:6565"
CHUNK = 4096																	# Most bytes a command carries
UNITS = (8,9,10,11)

class ControlError(Exception):
	pass

# *******************************************************************************************
#
#										The link
#
# *******************************************************************************************

class Link:
	"""Lines to the emulator, and lines back"""

	def __init__(self,port):
		self.buffer = b""
		self.socket = self.serial = None
		if port.startswith("tcp:"):
			host,number = port[4:].rsplit(":",1)
			try:
				self.socket = socket.create_connection((host,int(number)),timeout = 5)
			except OSError as e:
				raise ControlError("Can't connect to {0} : is c264 running with -control ? ({1})".format(port,e))
			self.socket.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
			self.socket.settimeout(0.1)
		else:
			try:
				import serial
			except ImportError:
				raise ControlError("The board needs pyserial : pip install pyserial")
			try:
				self.serial = serial.Serial(port,115200,timeout = 0.1)
			except serial.SerialException as e:
				raise ControlError("Can't open {0} ({1})".format(port,e))
		try:
			self.hello()
		except ControlError:
			self.shut()
			raise

	def send(self,data):
		if self.socket is not None:
			self.socket.sendall(data)
		else:
			self.serial.write(data)

	def receive(self):
		"""What has come, waiting a tenth of a second for something"""
		if self.serial is not None:
			return self.serial.read(max(1,self.serial.in_waiting))
		try:
			data = self.socket.recv(65536)
		except socket.timeout:
			return b""
		if data == b"":
			raise ControlError("The emulator has closed the connection")
		return data

	def line(self,timeout):
		"""The next line, or None if it doesn't come in time"""
		end = time.time() + timeout
		while b"\n" not in self.buffer:
			if time.time() > end:
				return None
			self.buffer += self.receive()
		line,self.buffer = self.buffer.split(b"\n",1)
		return line.decode("latin-1").strip()

	def hello(self):
		"""Say HELLO until it is answered. Whatever of the log comes first is passed over"""
		for attempt in range(5):
			self.send(b"\nHELLO\n")
			end = time.time() + 2
			while time.time() < end:
				line = self.line(end - time.time())
				if line is not None and line.startswith("OK C264CONTROL"):
					# If it was slow there may be another answer coming.
					time.sleep(0.05 if attempt == 0 else 0.5)
					self.receive()
					self.buffer = b""
					return
		raise ControlError("It doesn't answer : is the emulator running ?")

	def command(self,*words,timeout = 15):
		"""Do a command : what it replied after OK"""
		self.send(" ".join(str(w) for w in words).encode("latin-1") + b"\n")
		reply = self.line(timeout)
		if reply is None:
			raise ControlError("{0} : no reply".format(words[0]))
		if reply.startswith("ERR"):
			raise ControlError("{0} : {1}".format(words[0].lower(),reply[4:]))
		if not reply.startswith("OK"):
			raise ControlError("{0} : a strange reply, {1}".format(words[0],reply[:40]))
		return reply[3:]

	def shut(self):
		(self.socket or self.serial).close()

def hexName(name):
	return name.encode("utf-8").hex()

# *******************************************************************************************
#
#										The emulator
#
# *******************************************************************************************

KEYS = { "return":0x0D,"stop":0x03,"home":0x13,"clr":0x93,"del":0x14,"inst":0x94,"esc":0x1B,
		 "up":0x91,"down":0x11,"left":0x9D,"right":0x1D,
		 "f1":0x85,"f2":0x89,"f3":0x86,"help":0x8C }
REGISTERS = ("PC","A","X","Y","SP","P")

class Emulator:
	"""Everything control.c can do. Use it with "with", so the log goes back on after"""

	def __init__(self,port = BOARD):
		self.link = Link(port)

	def __enter__(self):
		return self

	def __exit__(self,*error):
		try:
			self.link.command("BYE",timeout = 2)
		except (ControlError,OSError):
			pass
		self.link.shut()

	#
	#		Files on the storage.
	#
	def list(self,directory = "/"):
		"""(name, is it a directory, size), directories first"""
		entries = []
		for item in filter(None,self.link.command("DIR",hexName(directory)).split(",")):
			kind,size,name = item.split(":")
			entries.append((bytes.fromhex(name).decode("utf-8","replace"),kind == "D",int(size,16)))
		return sorted(entries,key = lambda e : (not e[1],e[0].lower()))

	def read(self,name,progress = None):
		data = b""
		while True:
			part = bytes.fromhex(self.link.command("READ",hexName(name),"{0:X}".format(len(data)),"{0:X}".format(CHUNK)))
			data += part
			if progress:
				progress(len(data))
			if len(part) < CHUNK:
				return data

	def write(self,name,data,progress = None):
		"""Write a whole file. If it is the disk in a unit, the unit is given it again after"""
		units = [u for u in UNITS if self.disk(u).strip("/") == name.strip("/")]
		for u in units:
			self.mount(u,None)
		self.link.command("CREATE",hexName(name))
		for at in range(0,len(data),CHUNK):
			part = data[at:at + CHUNK]
			self.link.command("WRITE",hexName(name),"{0:X}".format(at),part.hex())
			if progress:
				progress(at + len(part))
		for u in units:
			self.mount(u,name)

	def delete(self,name):
		for u in UNITS:
			if self.disk(u).strip("/") == name.strip("/") != "":
				self.mount(u,None)
		self.link.command("DELETE",hexName(name))

	def rename(self,old,new):
		self.link.command("RENAME",hexName(old),hexName(new))

	def makeDirectory(self,name):
		self.link.command("MKDIR",hexName(name))

	def newDisk(self,name,title,ident = "01"):
		self.link.command("NEWDISK",hexName(name),title.upper()[:16].encode("ascii","replace").hex(),
						  ident.upper().ljust(2)[:2].encode("ascii","replace").hex())
	#
	#		Disks, tapes, cartridges, and starting things.
	#
	def mount(self,unit,name):
		if name is None:
			self.link.command("UNMOUNT",unit - 8)
		else:
			self.link.command("MOUNT",unit - 8,hexName(name))

	def disk(self,unit):
		return bytes.fromhex(self.link.command("DISK",unit - 8)).decode("utf-8","replace")

	def start(self,name):
		self.link.command("START",hexName(name))

	def tape(self,name):
		self.link.command("TAPE",*([hexName(name)] if name else []))

	def play(self,on = True):
		self.link.command("PLAY",1 if on else 0)

	def cartridge(self,name):
		self.link.command("CART",*([hexName(name)] if name else []))
	#
	#		Typing, the joysticks, the screen.
	#
	def status(self):
		"""Is it stopped, still typing, still starting something"""
		return [w == "1" for w in self.link.command("STATUS").split()]

	def type(self,text,timeout = 60):
		"""Type text : \\n is RETURN, and {up} {f1} and so on are keys. Waits until it has been"""
		codes = bytearray()
		for part in re.split(r"(\{\w+\})",text.replace("\\n","\n")):
			if part[1:-1].lower() in KEYS and part.startswith("{"):
				codes.append(KEYS[part[1:-1].lower()])
				continue
			for c in part:
				if c != "\n" and not " " <= c <= "}":
					raise ControlError("{0!r} can't be typed".format(c))
				codes.append(ord(c))
		for at in range(0,len(codes),200):
			self.link.command("TYPE",codes[at:at + 200].hex())
			end = time.time() + timeout
			while self.status()[1]:
				if time.time() > end:
					raise ControlError("The computer isn't taking what is typed")
				time.sleep(0.05)

	def screen(self):
		"""The text screen's 25 lines, without the spaces on their ends"""
		codes = bytes.fromhex(self.link.command("SCREEN"))
		text = "".join("@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_"[c] if c < 32 else chr(c) if c < 64 else "." for c in (c & 0x7F for c in codes))
		return [text[i:i + 40].rstrip() for i in range(0,1000,40)]

	def waitReady(self,timeout = 60):
		"""Wait until READY. is the last thing on the screen, and stays there"""
		end,last = time.time() + timeout,None
		while time.time() < end:
			lines = [l for l in self.screen() if l != ""]
			if lines and lines[-1] == "READY." and lines == last:
				return
			last = lines
			time.sleep(0.3)
		raise ControlError("READY. hasn't come")

	def joystick(self,port,bits):
		self.link.command("JOY",port,"{0:X}".format(bits))

	def picture(self):
		"""The display : width, height, and its pixels (red, green, blue)"""
		width,height = (int(w,16) for w in self.link.command("SHOT").split())
		rows = []
		while len(rows) < height:
			count,data = self.link.command("ROWS","{0:X}".format(len(rows))).split(" ")
			for row in data.split(";"):
				if row == "=":
					rows.append(rows[-1])
				else:
					runs = bytes.fromhex(row)
					rows.append(b"".join(bytes((runs[i + 3],runs[i + 2],runs[i + 1])) * runs[i] for i in range(0,len(runs),4)))
		return width,height,rows
	#
	#		The CPU and memory.
	#
	def registers(self):
		values = [int(w,16) for w in self.link.command("REGS").split()]
		return dict(zip(REGISTERS + ("CYCLES",),values))

	def setRegister(self,name,value):
		self.link.command("SETREG",name,"{0:X}".format(value))

	def peek(self,address,count = 1,ram = False):
		data = b""
		while len(data) < count:
			data += bytes.fromhex(self.link.command("PEEKRAM" if ram else "PEEK","{0:X}".format((address + len(data)) & 0xFFFF),
													"{0:X}".format(min(CHUNK,count - len(data)))))
		return data

	def poke(self,address,data,ram = False):
		for at in range(0,len(data),CHUNK):
			self.link.command("POKERAM" if ram else "POKE","{0:X}".format(address + at),bytes(data[at:at + CHUNK]).hex())

	def load(self,data):
		"""Put a .prg in memory, with BASIC's program ended after it, as LOAD does. Where it went"""
		start,data = data[0] | (data[1] << 8),data[2:]
		end = start + len(data)
		self.poke(start,data,True)
		self.poke(0x2D,bytes([end & 0xFF,end >> 8] * 3))
		self.poke(0x9D,bytes([end & 0xFF,end >> 8]))
		return start,end

	def stop(self):
		self.link.command("STOP")

	def run(self):
		self.link.command("RUN")

	def step(self):
		self.link.command("STEP")

	def breakpoint(self,address):
		self.link.command("BREAK",*([] if address is None else ["{0:X}".format(address)]))

	def waitStopped(self,timeout = 60):
		end = time.time() + timeout
		while not self.status()[0]:
			if time.time() > end:
				raise ControlError("It hasn't got to the breakpoint")
			time.sleep(0.02)

	def reset(self,power = False):
		self.link.command("POWER" if power else "RESET")

def png(width,height,rows):
	"""A picture as a .png file"""
	def chunk(kind,data):
		return struct.pack(">I",len(data)) + kind + data + struct.pack(">I",zlib.crc32(kind + data))
	return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR",struct.pack(">IIBBBBB",width,height,8,2,0,0,0)) + \
		chunk(b"IDAT",zlib.compress(b"".join(b"\0" + r for r in rows))) + chunk(b"IEND",b"")

# *******************************************************************************************
#
#									The command line
#
# *******************************************************************************************

HELP = """files on the SD card (the PC version's -storage) :
  ls [dir]                     list them
  get <file> [local]           copy one here
  put <local> [file or dir/]   copy one there
  rm <file>                    delete one, or an empty directory
  mv <old> <new>               rename one
  mkdir <dir>
  newdisk <file> [title] [id]  a blank .d64, .d71 or .d81

disks, tapes and cartridges :
  start <file>                 power on, and run any type of file
  send <local>                 put, then start
  disk [unit] [file or dir]    put a disk in a unit, or say what is in them
  eject [unit]                 the unit is at the top of the card
  tape <file>, play, stoptape, eject tape
  cart <file>, eject cart

the computer :
  type <text>                  \\n is RETURN ; {stop} {home} {clr} {del} {inst} {esc} {up}
                               {down} {left} {right} {f1} {f2} {f3} {help} are keys.
                               -w waits for READY. after
  joy <port> [up down left right fire]   hold a joystick ; nothing lets go
  screen                       the text on the screen
  shot [file.png]              a picture of the display
  reset, power                 the reset button (memory is kept), or off and on

the CPU, and the debugger :
  stop, run                    the same as F10
  step [n]
  break [address]              stop when the CPU gets there. No address : don't
  regs [name=value ...]        show them, or change them : pc a x y sp p
  peek <address> [count]       as the CPU sees it ; -r for RAM under ROM
  poke <address> <byte> ...    as the CPU would, I/O too ; -r for RAM under ROM or I/O
  load <local.prg>             put a program in memory, at its own address

Addresses, counts and bytes are in hex. # before one makes it decimal."""

def number(text):
	try:
		return int(text[1:]) if text.startswith("#") else int(text.lstrip("$"),16)
	except ValueError:
		raise ControlError("{0} isn't a number".format(text))

def progress(name,total):
	"""Says how far a long copy has got, if there is someone to see it"""
	if total < CHUNK * 8 or not sys.stderr.isatty():
		return None
	def show(done):
		print("\r{0} : {1}%".format(name,done * 100 // total),end = "\n" if done >= total else "",file = sys.stderr,flush = True)
	return show

def put(e,local,name = ""):
	with open(local,"rb") as f:
		data = f.read()
	if name == "" or name.endswith("/"):
		name += os.path.basename(local)
	e.write(name,data,progress(name,len(data)))
	print("{0} : {1} bytes".format(name,len(data)))
	return name

def dump(address,data):
	for i in range(0,len(data),16):
		row = data[i:i + 16]
		print("{0:04X}  {1:<47}  {2}".format((address + i) & 0xFFFF,row.hex(" ").upper(),"".join(chr(b) if 32 <= b < 127 else "." for b in row)))

def showRegisters(e):
	r = e.registers()
	flags = "".join(f if r["P"] & (0x80 >> i) else "." for i,f in enumerate("NV-BDIZC"))
	print("PC={PC:04X}  A={A:02X}  X={X:02X}  Y={Y:02X}  SP={SP:02X}  P={P:02X}  {0}  cycles {CYCLES}".format(flags,**r))

def unitOf(text):
	if not text.isdigit() or int(text) not in UNITS:
		raise ControlError("Units are 8 to 11, not {0}".format(text))
	return int(text)

def ls(e,w,args):
	for name,isDirectory,size in e.list(w[0] if w else "/"):
		print("{0:>10}  {1}".format("" if isDirectory else size,name + ("/" if isDirectory else "")))

def get(e,w,args):
	data = e.read(w[0])
	local = w[1] if len(w) > 1 else os.path.basename(w[0])
	with open(local,"wb") as f:
		f.write(data)
	print("{0} : {1} bytes".format(local,len(data)))

def disk(e,w,args):
	if len(w) == 0:
		for u in UNITS:
			print("Unit {0:<3} {1}".format(u,e.disk(u)))
	else:
		e.mount(unitOf(w[0]) if len(w) > 1 else 8,w[-1])

def eject(e,w,args):
	if w == ["tape"]:
		e.tape(None)
	elif w == ["cart"]:
		e.cartridge(None)
	else:
		e.mount(unitOf(w[0]) if w else 8,None)

def typeText(e,w,args):
	e.type(" ".join(w))
	if args.wait:
		e.waitReady()

def joy(e,w,args):
	bits = { "up":1,"down":2,"left":4,"right":8,"fire":16 }
	if w[0] not in ("1","2") or any(d not in bits for d in w[1:]):
		raise ControlError("joy <1 or 2> [up down left right fire]")
	e.joystick(int(w[0]),sum(bits[d] for d in set(w[1:])))

def shot(e,w,args):
	name = w[0] if w else "shot.png"
	with open(name,"wb") as f:
		f.write(png(*e.picture()))
	print(name)

def step(e,w,args):
	for i in range(number(w[0]) if w else 1):
		e.step()
	showRegisters(e)

def regs(e,w,args):
	for setting in w:
		name,equals,value = setting.partition("=")
		if equals == "" or name.upper() not in REGISTERS:
			raise ControlError("regs [name=value ...], and the names are pc a x y sp p")
		e.setRegister(name.upper(),number(value))
	showRegisters(e)

def load(e,w,args):
	with open(w[0],"rb") as f:
		start,end = e.load(f.read())
	print("${0:04X}-${1:04X}".format(start,end - 1))

# What each does, and the fewest and most words that can follow it.
COMMANDS = {
	"ls":(ls,0,1),"get":(get,1,2),
	"put":(lambda e,w,a : put(e,*w),1,2),
	"rm":(lambda e,w,a : e.delete(w[0]),1,1),
	"mv":(lambda e,w,a : e.rename(*w),2,2),
	"mkdir":(lambda e,w,a : e.makeDirectory(w[0]),1,1),
	"newdisk":(lambda e,w,a : e.newDisk(w[0],*(w[1:] or [os.path.splitext(os.path.basename(w[0]))[0]])),1,3),
	"start":(lambda e,w,a : e.start(w[0]),1,1),
	"send":(lambda e,w,a : e.start(put(e,w[0])),1,1),
	"disk":(disk,0,2),"eject":(eject,0,1),
	"tape":(lambda e,w,a : e.tape(w[0]),1,1),
	"play":(lambda e,w,a : e.play(),0,0),
	"stoptape":(lambda e,w,a : e.play(False),0,0),
	"cart":(lambda e,w,a : e.cartridge(w[0]),1,1),
	"type":(typeText,1,999),"joy":(joy,1,6),
	"screen":(lambda e,w,a : print("\n".join(e.screen())),0,0),
	"shot":(shot,0,1),
	"reset":(lambda e,w,a : e.reset(),0,0),
	"power":(lambda e,w,a : e.reset(True),0,0),
	"stop":(lambda e,w,a : (e.stop(),showRegisters(e)),0,0),
	"run":(lambda e,w,a : e.run(),0,0),
	"step":(step,0,1),
	"break":(lambda e,w,a : e.breakpoint(number(w[0]) if w else None),0,1),
	"regs":(regs,0,6),
	"peek":(lambda e,w,a : dump(number(w[0]),e.peek(number(w[0]),number(w[1]) if len(w) > 1 else 0x40,a.ram)),1,2),
	"poke":(lambda e,w,a : e.poke(number(w[0]),bytes(number(b) & 0xFF for b in w[1:]),a.ram),2,999),
	"load":(load,1,1),
}

def main():
	parser = argparse.ArgumentParser(description = "Control the Commodore 264 emulator, on the board or the PC.",
		formatter_class = argparse.RawDescriptionHelpFormatter,epilog = HELP)
	parser.add_argument("-p","--pc",action = "store_true",help = "the PC version (run it with -control), not the board")
	parser.add_argument("--port",help = "the board's port ({0} if not given), or tcp:<host>:<port>".format(BOARD))
	parser.add_argument("-w","--wait",action = "store_true",help = "type : wait for READY. after")
	parser.add_argument("-r","--ram",action = "store_true",help = "peek, poke : RAM, whatever is in front of it")
	parser.add_argument("command",nargs = "?",help = "one of those below")
	parser.add_argument("words",nargs = argparse.REMAINDER,help = "what follows it")
	args = parser.parse_args()
	if args.command is None:
		parser.print_help()
		return
	function,fewest,most = COMMANDS.get(args.command.lower(),(None,0,0))
	if function is None:
		raise ControlError("There's no command {0}. Run it with nothing to see them".format(args.command))
	if not fewest <= len(args.words) <= most:
		raise ControlError("{0} : too {1} words after it. Run this with nothing to see what it wants".format(args.command,"few" if len(args.words) < fewest else "many"))
	with Emulator(args.port or (PC if args.pc else BOARD)) as e:
		function(e,args.words,args)

if __name__ == "__main__":
	try:
		main()
	except (ControlError,OSError) as e:
		print("control.py : {0}".format(e),file = sys.stderr)
		sys.exit(1)
