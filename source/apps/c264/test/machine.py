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

program = sys.argv[1]
failed = 0

def run(options,frames = 600):
	"""Run the emulator : its log, and the screen's lines (without the '|')"""
	result = subprocess.run([program,"-headless","-fast","-frames",str(frames),"-dump"] + options,
							capture_output = True,text = True,timeout = 120)
	log = result.stdout.split("\n")
	screen = [l[1:] for l in log if l.startswith("|")]
	return log,screen

def check(name,ok,detail = ""):
	global failed
	print("  {0:<44} {1}{2}".format(name,"pass" if ok else "FAIL",("  ("+detail+")") if not ok and detail else ""))
	if not ok:
		failed += 1

def jiffies(log):
	for l in log:
		if l.startswith("Frames "):
			return int(l.split("jiffies ")[1])
	return -1

def screenHas(screen,text):
	return any(l.rstrip() == text for l in screen)

print("The machine :")
#
#		Booting, and the clock.
#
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
loader = "".join("{0} DATA {1}\\n".format(100 + i,",".join(str(b) for b in code[i:i+16])) for i in range(0,len(code),16))
loader += "10 FOR I=0 TO {0}:READ A:POKE 1630+I,A:NEXT\\n20 PRINT CHR$(147);:SYS 1630\\nRUN\\n".format(len(code)-1)
_,screen = run(["-type",loader],1800)
check("Hannes 256K : four banks, from $1000 and $4000",screenHas(screen,"ABCDABCDDDDDABCD"),screen[0] if screen else "")
test = "POKE 64790,42:POKE 64784,255\\nPRINT PEEK(64790)\\n"
_,screen = run(["-nohannes","-type",test])
check("-nohannes : $FD16 is the user port",screenHas(screen," 255"))
#
#		Disks : a program and a file saved, copied, scratched and loaded, in a directory and
#		in each kind of image (made by HEADER in a blank one).
#
diskTest = '10 PRINT "HELLO"\\nDSAVE "ONE"\\nNEW\\n10 OPEN 2,8,2,"SEQF,S,W":FOR I=1 TO 300\\n20 PRINT#2,I:NEXT:CLOSE 2\\nRUN\\n' \
		   'COPY "ONE" TO "TWO"\\nSCRATCH "ONE"\\nY\\nSCNCLR:DLOAD "TWO"\\nRUN\\nDIRECTORY\\nPRINT DS$\\n'
for kind,size in (("directory",0),("d64",174848),("d71",349696),("d81",819200)):
	with tempfile.TemporaryDirectory() as directory:
		disk = directory
		text = diskTest
		if size > 0:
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
	crossings = sum(1 for i in range(1,len(middle)) if (middle[i - 1] < 0) != (middle[i] < 0))
	check("SOUND 1,800 is {0} Hz {1}".format(expect,standard),abs(crossings / 2 - expect) < 2,"{0} Hz".format(crossings / 2))

print("The machine : {0}".format("all passed" if failed == 0 else "{0} failed".format(failed)))
sys.exit(failed)
