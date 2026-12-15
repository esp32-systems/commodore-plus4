# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      survey.py
#       Purpose :   Runs software here and in VICE, and puts their pictures side by side
#       Date :      15th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 survey.py <output directory> <seconds> <file or directory> ...
#
#       Each program, disk, tape and cartridge is started in build/c264 and in xplus4 (with a
#       1541, as it has one), headless and as fast as they go, and left for so many emulated
#       seconds. The output directory gets a picture from each, and sheet.png : this on the
#       left, VICE on the right. They aren't in step, so a difference needs looking at.
#
#       Needs VICE's xplus4, and ImageMagick's montage.
#
# *******************************************************************************************

import os,re,subprocess,sys,concurrent.futures

root = os.path.join(os.path.dirname(os.path.abspath(__file__)),"..","..")
emulator = os.path.join(root,"build","c264")
types = (".prg",".p00",".d64",".d71",".d81",".tap",".crt",".bin",".rom")
output,seconds,wanted = os.path.abspath(sys.argv[1]),int(sys.argv[2]),sys.argv[3:]

def files(names):
	"""The files to run : those named, and those in the directories named"""
	# A directory's files are in name order.
	for name in names:
		if os.path.isdir(name):
			yield from (os.path.join(name,f) for f in sorted(os.listdir(name)) if f.lower().endswith(types))
		else:
			yield name

def vice(name):
	"""How xplus4 is given a file"""
	# VICE needs to be told what sort of file it is. A cartridge in two files is given as both.
	lower = name.lower()
	if lower.endswith(".crt"):
		with open(name,"rb") as f:
			packed = f.read(14) == b"PLUS4 CARTRIDG"
		if "(Low ROM)" in name:
			return ["-c1lo",name,"-c1hi",name.replace("(Low ROM)","(High ROM)")]
		return ["-cartcrt",name] if packed else ["-c1lo",name]
	if lower.endswith((".bin",".rom")):
		return ["-cart" if os.path.getsize(name) > 0x8000 else "-c1lo",name]
	if lower.endswith(".prg"):
		return ["-autostartprgmode","1","-autostart",name]
	drive = "1581" if lower.endswith(".d81") else "1571" if lower.endswith(".d71") else "1541"
	return ["-drive8type",drive,"-autostart",name]

def run(number,name):
	"""Run a file in both : what it is called, and what this emulator had to say"""
	ours,theirs = (os.path.join(output,"{0:03}-{1}".format(number,w)) for w in ("c264.ppm","vice.png"))
	# Pictures left from last time would look like this one's.
	for f in (ours,theirs):
		if os.path.exists(f):
			os.remove(f)
	log = ""
	try:
		# Ours, for that many PAL frames.
		log = subprocess.run([emulator,"-headless","-nosettings","-fast","-frames",str(seconds * 50),"-screenshot",ours,os.path.abspath(name)],
								capture_output = True,text = True,errors = "replace",timeout = 300).stdout
		# VICE has no window or sound, and stops after that many cycles.
		subprocess.run(["xplus4","-default","-console","-sounddev","dummy","-warp","-memoryexphack","2",
						"-limitcycles",str(seconds * 1773447),"-exitscreenshot",theirs] + vice(os.path.abspath(name)),
								capture_output = True,timeout = 300)
	except subprocess.TimeoutExpired as e:
		log += "\nToo slow : "+e.cmd[0]
	# Only the lines of the log worth reading, each once.
	said = sorted(set(l for l in log.split("\n") if re.search("drive code|Can't|[Ee]rror|Too slow",l)))
	return number,name,ours,theirs,said

os.makedirs(output,exist_ok = True)
tiles = []
# Six at a time, but the results come in order.
with concurrent.futures.ThreadPoolExecutor(max_workers = 6) as pool:
	for number,name,ours,theirs,said in pool.map(lambda a:run(*a),enumerate(files(wanted),1)):
		print("{0:3} {1}{2}".format(number,os.path.relpath(name),"".join("\n        "+s for s in said)),flush = True)
		# The two pictures side by side ; red if there isn't one.
		for which,picture in (("c264",ours),("VICE",theirs)):
			title = "{0} {1} {2}".format(number,which,os.path.basename(name)[:26])
			tiles += ["-label",title,picture if os.path.exists(picture) else "xc:red"]
subprocess.run(["montage"] + tiles + ["-tile","6x","-geometry","300x200+3+3",os.path.join(output,"sheet.png")])
