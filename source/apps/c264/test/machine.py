# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      machine.py
#       Purpose :   The machine's regression tests : build/c264, headless
#       Date :      15th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 machine.py <build/c264>
#
#       Each test runs the emulator headless and fast for some frames, then checks the
#       screen's text (-dump), the log, or a recording (-wav). Prints each result ; the
#       exit code is the number that failed.
#
# *******************************************************************************************

import os,subprocess,sys,tempfile,wave,struct

# The emulator, and how many tests have gone wrong.
program = sys.argv[1]
failed = 0

def run(options,frames = 600,settings = False):
	"""Run the emulator : its log, and the screen's lines (without the '|')"""
	result = subprocess.run([program,"-headless","-fast","-frames",str(frames),"-dump"] + ([] if settings else ["-nosettings"]) + options,
							capture_output = True,text = True,timeout = 120)
	log = result.stdout.split("\n")
	screen = [l[1:] for l in log if l.startswith("|")]
	return log,screen

# A test's name, whether it passed, and what to show if it didn't.
def check(name,ok,detail = ""):
	global failed
	print("  {0:<44} {1}{2}".format(name,"pass" if ok else "FAIL",("  ("+detail+")") if not ok and detail else ""))
	if not ok:
		failed += 1

# The clock ($A3-$A5) as it was at the end, which -dump logs.
def jiffies(log):
	for l in log:
		if l.startswith("Frames "):
			return int(l.split("jiffies ")[1])
	return -1

# Is there a line on the screen that is just this ?
def screenHas(screen,text):
	return any(l.rstrip() == text for l in screen)

print("The machine :")
#
#		Booting, and the clock.
#
# PAL has 50 frames a second, so each is 1.2 of a jiffy.
for standard,perFrame in (("-ntsc",1.0),("-pal",1.2)):
	log600,screen = run([standard],600)
	log1200,_ = run([standard],1200)
	check("boots to READY. "+standard,screenHas(screen," COMMODORE BASIC V3.5 60671 BYTES FREE") and screenHas(screen,"READY."))
	rate = (jiffies(log1200) - jiffies(log600)) / 600
	check("jiffy clock 60 a second "+standard,abs(rate - perFrame) < 0.01,"{0:.3f} a frame".format(rate))
#
#		The Hannes 256K : four banks from $4000 (bit 7 set) or $1000, $0000-$0FFF always
#		the stock bank, and the TED (which shows the screen at $0C00) untroubled. A machine
#		code routine does it, as BASIC is above $1000 : it stores the bank's number + 65 at
#		$2000 and $5000 in each, then reads them all back to the screen.
#
code = [0x78,0xA2,0x03,							# sei : ldx #3
	0x8E,0x16,0xFD,0x8A,0x18,0x69,0x01,0x8D,0x00,0x20,0x8D,0x00,0x50,0xCA,0x10,0xF0,	# banks 3-0, from $1000
	0xA2,0x03,
	0x8E,0x16,0xFD,0xAD,0x00,0x20,0x9D,0x00,0x0C,0xAD,0x00,0x50,0x9D,0x04,0x0C,0xCA,0x10,0xEE,
	0xA2,0x83,
	0x8E,0x16,0xFD,0xAD,0x00,0x20,0x9D,0x88,0x0B,0xAD,0x00,0x50,0x9D,0x8C,0x0B,0xCA,0x30,0xEE,
	0xA9,0xFF,0x8D,0x16,0xFD,0x58,0x60]				# bank 3 again : cli : rts
# The code goes in as DATA, 16 to a line, then is put at 1630 (the tape buffer) and run.
loader = "".join("{0} DATA {1}\\n".format(100 + i,",".join(str(b) for b in code[i:i+16])) for i in range(0,len(code),16))
loader += "10 FOR I=0 TO {0}:READ A:POKE 1630+I,A:NEXT\\n20 PRINT CHR$(147);:SYS 1630\\nRUN\\n".format(len(code)-1)
_,screen = run(["-type",loader],1800)
check("Hannes 256K : four banks, from $1000 and $4000",screenHas(screen,"ABCDABCDDDDDABCD"),screen[0] if screen else "")
# Without it, what is written to $FD16 is lost, and $FD10 reads back.
test = "POKE 64790,42:POKE 64784,255\\nPRINT PEEK(64790)\\n"
_,screen = run(["-nohannes","-type",test])
check("-nohannes : $FD16 is the user port",screenHas(screen," 255"))
#
#		Disks : a program and a file saved, copied, scratched and loaded, in a directory and
#		in each kind of image (made by HEADER in a blank one).
#
diskTest = '10 PRINT "HELLO"\\nDSAVE "ONE"\\nNEW\\n10 OPEN 2,8,2,"SEQF,S,W":FOR I=1 TO 300\\n20 PRINT#2,I:NEXT:CLOSE 2\\nRUN\\n' \
		   'COPY "ONE" TO "TWO"\\nSCRATCH "ONE"\\nY\\nSCNCLR:DLOAD "TWO"\\nRUN\\nDIRECTORY\\nPRINT DS$\\n'
# The same commands on each, starting with a HEADER for those that are images.
for kind,size in (("directory",0),("d64",174848),("d71",349696),("d81",819200)):
	with tempfile.TemporaryDirectory() as directory:
		disk = directory
		text = diskTest
		if size > 0:
			# An image starts as zeros, the right size for its kind.
			disk = os.path.join(directory,"test."+kind)
			with open(disk,"wb") as f:
				f.write(bytes(size))
			text = 'HEADER "TEST",D0,I01\\nY\\n' + text
		log,screen = run(["-disk",disk,"-type",text],2500)
		ok = screenHas(screen,"HELLO") and any('"TWO"' in l for l in screen) and any('7    "SEQF"' in l for l in screen) \
			and not any('"ONE"' in l for l in screen) and screenHas(screen,"00, OK,00,00")
		check("disk commands : "+kind,ok," / ".join(l.strip() for l in screen if l.strip())[-200:])
#
#		The keyboard : the matrix, the PC's keys, the keypad.
#
_,screen = run(["-keys",'10 PRINT "A$=";23*4+1:GOTO 10\\nLIST\\n'])
check("typing through the matrix",screenHas(screen,'10 PRINT "A$=";23*4+1:GOTO 10'))
_,screen = run(["-pctype","print 6]7'@x[@;print 1-2,7/2\\n"],900)
check("PC keys : ] ' [ ; - / and shift-2",screenHas(screen," 42 X@") and screenHas(screen,"-1         3.5"))
_,screen = run(["-pctype","print {KP1}{KP2}{KP+}{KP3}{KP*}{KP4}{KP-}{KP5}{KP/}{KP5}{KP.}{KP5}{KPENTER}"],900)
check("keypad : 1-5 + * - / . Enter",screenHas(screen," 23.0909091"))
_,screen = run(["-pctype","a{KP=}{KP9}{KP8}{KP0}{KP6}{KP7}{KPENTER}print a\\n"],900)
check("keypad : = 0 6-9",screenHas(screen," 98067"))
_,screen = run(["-pctype","print 7{LEFT}8{BACKSPACE}9\\n"],900)
check("cursor left, backspace",screenHas(screen," 9"))
_,screen = run(["-pctype","10 goto 10\\nrun\\n{ESC}"],900)
check("Esc is RUN/STOP",screenHas(screen,"BREAK IN 10"))
#
#		The joysticks, through BASIC's JOY().
#
# JOY() gives 1 to 8 clockwise for the directions, and adds 128 for fire. Port 2's bits are the
# same.
for joy,expect in (("1:17","J 129  0"),("2:8","J 0  3"),("1:10","J 4  0"),("2:16","J 0  128")):
	_,screen = run(["-joy",joy+"@400","-type",'10 A=JOY(1)+JOY(2):IF A=0 THEN 10\\n20 PRINT "J";JOY(1);JOY(2)\\nRUN\\n'])
	check("joystick "+joy,screenHas(screen,expect))
#
#		The sound : voice 1's frequency, counted from a recording.
#
for standard,expect in (("-ntsc",501.6),("-pal",497.1)):
	with tempfile.TemporaryDirectory() as directory:
		name = os.path.join(directory,"sound.wav")
		run([standard,"-wav",name,"-type","VOL 8:SOUND 1,800,600\\n"],400)
		w = wave.open(name)
		rate = w.getframerate()
		data = struct.unpack("<{0}h".format(w.getnframes()),w.readframes(w.getnframes()))
	middle = data[len(data) // 2:len(data) // 2 + rate]								# A second, from the middle
	# Each wave crosses 0 twice.
	crossings = sum(1 for i in range(1,len(middle)) if (middle[i - 1] < 0) != (middle[i] < 0))
	check("SOUND 1,800 is {0} Hz {1}".format(expect,standard),abs(crossings / 2 - expect) < 2,"{0} Hz".format(crossings / 2))

#
#		The turbo CPU : 8 times the work, with the clock and the sound as they were.
#
count = '10 TI$="000000":A=0\\n20 A=A+1:IF TI<300 THEN 20\\n30 PRINT "N";A\\nRUN\\n'
done = []
# Count for 5 seconds by the computer's own clock, at each speed.
for options in ([],["-turbo"]):
	log,screen = run(options + ["-type",count],1200)
	line = [l for l in screen if l.startswith("N")]
	done.append(int(line[0][1:]) if line else 0)
check("turbo : BASIC does 8 times as much or more",done[0] > 0 and done[1] >= 8 * done[0],str(done))
log600,_ = run(["-turbo"],600)
log1200,_ = run(["-turbo"],1200)
check("turbo : the clock is still 60 a second",abs((jiffies(log1200) - jiffies(log600)) / 600 - 1.2) < 0.01)

#
#		The menu, with its own storage : a program, disks and a swap list, a blank tape, and a
#		cartridge that puts X on the screen. "-dump" prints the menu's lines after a '#'.
#
# A line of the menu has its name, then its value 14 along.
def menuHas(log,name,value):
	return any(l.startswith("#  "+name.ljust(14)+value) for l in log)

with tempfile.TemporaryDirectory() as storage:
	# Press keys with the menu's storage, and its settings used.
	def menu(keys,frames = 900,options = []):
		return run(["-storage",storage,"-pctype",keys] + options,frames,True)

	def put(name,data):
		with open(os.path.join(storage,name),"wb") as f:
			f.write(data)

	# The settings file's lines.
	def kept():
		name = os.path.join(storage,"C264.CFG")
		return open(name).read().split("\n") if os.path.exists(name) else []

	os.mkdir(os.path.join(storage,"games"))
	# A program as it is on disk : the address it loads at, then a line of BASIC.
	put("games/Hello.prg",bytes([1,16,14,16,10,0,0x99,0x22]) + b"MENU" + bytes([0x22,0,0,0]))	# 10 PRINT"MENU"
	put("games/Help.prg",bytes([1,16,14,16,10,0,0x99,0x22]) + b"HELP" + bytes([0x22,0,0,0]))
	put("games/Not a tape.tap",bytes(100))
	# A tape with a few pulses, which is enough to be one.
	put("games/Blank.tap",b"C16-TAPE-RAW" + bytes([1,1,0,0,100,0,0,0]) + bytes([50] * 100))
	for side in "AB":
		put("games/Side "+side+".d64",bytes(174848))
	put("games/autoswap.lst",b"Side A.d64\nSide B.d64\n")
	# "CBM" at $8007, and a 1 before it, has the kernal run this at $8000.
	code = bytes([0x4C,0x0A,0x80,0x4C,0x0A,0x80,0x01,0x43,0x42,0x4D]) + bytes([0xA9,0x18,0x8D,0x00,0x0C,0x4C,0x0A,0x80])
	put("games/Cart.bin",code.ljust(8192,b"\0"))

	log,screen = menu("{F12}")
	check("menu : F12 opens it",menuHas(log,"Unit 8","/") and menuHas(log,"Video","PAL"))
	log,screen = menu("{F12}{F12}print 7-1\\n")
	check("menu : F12 closes it, and the machine goes on",screenHas(screen," 6") and not menuHas(log,"Video",""))
	check("menu : nothing is kept if nothing is changed",kept() == [])
	log,screen = menu("{F12}\\ng\\nhelp\\n",1500)
	check("menu : starts a program, its name typed",screenHas(screen,"HELP") and screenHas(screen,"RUN"))
	check("menu : the folder is kept","folder=/games" in kept())
	log,screen = menu("{F12}{DOWN}\\nside b\\n{F12}directory\\n",1200)
	check("menu : puts a disk in unit 8","unit8=/games/Side B.d64" in kept() and any("Side B.d64" in l for l in log))
	log,screen = menu("{F11}{F12}")
	check("F11 : the next disk of the swap list",menuHas(log,"Unit 8","Side A.d64"))
	log,screen = menu("{F12}{DOWN}{DOWN}{DOWN}{DOWN}{DOWN}\\nnot\\n")
	check("menu : says if a file can't be used",any("can't be used" in l for l in log))
	log,screen = menu("{F12}{DOWN}{DOWN}{DOWN}{DOWN}{DOWN}\\nbl\\n{DOWN}\\n")
	check("menu : a tape, and PLAY",menuHas(log,"Tape","Blank.tap") and menuHas(log,"PLAY","pressed"))
	cart = "{F12}" + "{DOWN}" * 8 + "\\ncart\\n"
	log,screen = menu(cart)
	check("menu : plugs a cartridge in",len(screen) > 0 and screen[0].startswith("X"))
	log,screen = menu(cart + "{F12}\\n{HOME}\\n",1500)
	check("menu : takes it out again",menuHas(log,"Cartridge","none"))
	log,screen = menu(cart + "{F12}\\n{HOME}\\n{F12}",1500)
	check("menu : then the machine powers on",screenHas(screen,"READY."))
	log,screen = menu(cart + "{F12}{HOME}\\nhello\\n",2000)
	check("menu : a program starts with a cartridge in",screenHas(screen,"MENU"))
	log,screen = menu("{F12}" + "{DOWN}" * 9 + "{LEFT}{DOWN}{LEFT}{DOWN}{DOWN}{RIGHT}{ESC}",1500)
	check("menu : NTSC, 64K and the keypad are kept",all(l in kept() for l in ("video=ntsc","memory=64","keypad=1")))
	log,screen = menu("{F12}")
	check("the settings are used the next time",menuHas(log,"Video","NTSC") and menuHas(log,"Memory","64K ") and menuHas(log,"Keypad","joystick 1"))
	log,screen = menu("{F12}",600,["-pal","-hannes","-keyjoy","0"])
	check("the command line's are used instead of them",menuHas(log,"Video","PAL") and menuHas(log,"Memory","64K and") and menuHas(log,"Keypad","numbers"))

#
#		The debugger. Its page is printed after a '#', as the menu's is.
#
def debuggerLine(log,start):
	return next((l for l in log if l.startswith("#  " + start)),"")

log,_ = run(["-break","E1E7","-type","DIRECTORY\\n"],700)
check("debugger : stops at a breakpoint",any("breakpoint" in l for l in log) and debuggerLine(log,">*").startswith("#  >* e1e7  58         cli"))
log,_ = run(["-break","E1E7","-type","DIRECTORY\\n","-pctype","{F7}"],900)
check("debugger : F7 steps",debuggerLine(log,"> ").startswith("#  >  e1e8  60         rts"))
code = "10 FORI=0TO8:READA:POKE8192+I,A:NEXT:SYS8192\\n20 DATA32,4,32,96,169,65,141,0,12,96\\nRUN\\n".replace("TO8","TO9")		# jsr $2004 : rts : lda #65 : sta $c00 : rts
log,_ = run(["-break","2000","-type",code],900)
check("debugger : a breakpoint in RAM",debuggerLine(log,">*").startswith("#  >* 2000  20 04 20   jsr $2004"))
log,_ = run(["-break","2000","-type",code,"-pctype","~{F8}"],1200)
check("debugger : F8 steps over a JSR",debuggerLine(log,"> ").startswith("#  >  2003  60") and debuggerLine(log,"0c00  41") != "")
log,screen = run(["-pctype","{F10}{F10}print 7-1\\n"],900)
check("debugger : F10 stops, and runs again",screenHas(screen," 6") and debuggerLine(log,"Debugger") == "")
log,_ = run(["-pctype","{F10}e000{F9}{+F}{+F}{+0}{+0}"],900)
check("debugger : addresses, and F9",debuggerLine(log," * e000") != "" and debuggerLine(log,"ff00") != "")

#
#		Control from the PC, through control.py, with the emulator running meanwhile.
#
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),"..","..","..","scripts"))
import control,socket,time

with tempfile.TemporaryDirectory() as storage:
	with socket.socket() as s:																# A port that nothing is using
		s.bind(("127.0.0.1",0))
		port = s.getsockname()[1]
	emulator = subprocess.Popen([program,"-headless","-nosettings","-fast","-storage",storage,"-port",str(port)],
								stdin = subprocess.DEVNULL,stdout = subprocess.DEVNULL)
	try:
		time.sleep(0.5)
		with control.Emulator("tcp:127.0.0.1:{0}".format(port)) as e:
			e.waitReady()
			e.type("print 6*7\\n")
			e.waitReady()
			check("control : types, and reads the screen"," 42" in e.screen())
			data = bytes(i * 7 & 0xFF for i in range(10000))
			e.makeDirectory("sub")
			e.write("sub/a file.bin",data)
			e.rename("sub/a file.bin","sub/b.bin")
			check("control : files",e.read("sub/b.bin") == data and e.list("sub") == [("b.bin",False,10000)])
			e.delete("sub/b.bin")
			e.delete("sub")
			check("control : deletes them",e.list() == [])
			for kind in ("d64","d71","d81"):
				e.newDisk("new."+kind,"made here","x1")
				e.mount(9,"new."+kind)
				e.type('scnclr\\n10 print"on disk"\\ndsave"prog",u9\\nnew\\ndload"prog",u9\\nrun\\ndirectory u9\\n')
				e.waitReady()
				check("control : a new "+kind,"ON DISK" in e.screen() and any('"MADE HERE       " X1' in l for l in e.screen()) and e.disk(9).endswith("new."+kind))
			e.poke(0x2000,bytes([0xEE,0x00,0x0C,0x60]))										# inc $c00 : rts
			e.breakpoint(0x2000)
			e.type("scnclr:sys 8192\\n")
			e.waitStopped()
			before,was = e.peek(0x0C00)[0],e.registers()
			e.step()
			check("control : a breakpoint, and a step",was["PC"] == 0x2000 and e.registers()["PC"] == 0x2003 and e.peek(0x0C00)[0] == before + 1)
			e.setRegister("A",0x5A)
			check("control : sets a register",e.registers()["A"] == 0x5A)
			e.breakpoint(None)
			e.run()
			e.waitReady()
			e.poke(0xE000,b"\x12",True)
			check("control : RAM under the ROM",e.peek(0xE000,1,True) == b"\x12" and e.peek(0xE000) != b"\x12")
			e.poke(0xFF19,b"\x32")															# A red border, through the I/O
			time.sleep(0.2)
			width,height,rows = e.picture()
			red = rows[5][0:3]
			check("control : changes the TED, and takes a picture",(width,height) == (1280,720) and len(rows) == 720 and all(len(r) == 3840 for r in rows) and red[0] > red[1] + 40)
			e.write("run.prg",bytes([1,16,14,16,10,0,0x99,0x22]) + b"MENU" + bytes([0x22,0,0,0]))
			e.start("run.prg")
			while e.status()[2]:
				time.sleep(0.05)
			e.waitReady()
			check("control : starts a file","MENU" in e.screen())
			refused = False
			try:
				e.mount(8,"nothing.d64")
			except control.ControlError:
				refused = True
			check("control : says if something is wrong",refused)
		with control.Emulator("tcp:127.0.0.1:{0}".format(port)) as e:
			check("control : can connect again",e.status() == [False,False,False])
	except (control.ControlError,OSError) as error:
		check("control",False,str(error))
	finally:
		emulator.terminate()
		emulator.wait()

print("The machine : {0}".format("all passed" if failed == 0 else "{0} failed".format(failed)))
sys.exit(failed)
