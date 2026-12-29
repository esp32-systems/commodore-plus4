# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      getroms.py
#       Purpose :   Finds the Plus/4's ROMs among your files, whatever they are called.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 getroms.py <directory or .zip> [...]
#
#       They can't be downloaded from anywhere that is known to be allowed to give them away, so this looks through
#       what you have, and in zip files, for the right ones, by their SHA-256. They are put in build/roms/commodore-plus4 with
#       their right names, where the PC's emulator looks as well as in /systems/roms/commodore-plus4 on its storage. "control.py roms"
#       sends them from there to the SD card. See documents/roms.md.
#
import hashlib,os,sys,zipfile

TARGET = os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../build/roms/commodore-plus4")
ROMS = {                                                                        # Bytes, and SHA-256
    "3plus1-317053-01.bin":(16384,"628eb4b01b8701e6fc5bd4b7e9e6573deae47e0b0f8b150b4022596501d5131d"),
    "3plus1-317054-01.bin":(16384,"2e83bfdfd93a2d9e8adfe4bb302869a30eac12015f6b41302c9d1ed3bb83de16"),
    "basic-318006-01.bin":(16384,"cbf0c4dec44e3e203beaf09690e5c7f859b0eca164e789884161c8cb0e596567"),
    "kernal-318004-05.bin":(16384,"1f07270c43fc84d1556978e5bb3a6b08aa7b1253f2e46d1a452c89c972ae506b"),
    "kernal-318005-05.bin":(16384,"5c094751e8bbac217726e25e0864769aacb76f606f2ab807e10d420a5209aaf3"),
}

def Files(source):                                                              # (where, size, a function to read it) of each
    if os.path.isfile(source): paths = [source]
    else: paths = [os.path.join(base,name) for base,_,names in os.walk(source) for name in sorted(names)]
    for path in paths:
        if path.lower().endswith(".zip") and zipfile.is_zipfile(path):
            with zipfile.ZipFile(path) as z:
                for info in z.infolist(): yield path + " : " + info.filename,info.file_size,lambda: z.read(info)
        else: yield path,os.path.getsize(path),lambda: open(path,"rb").read()

def Main(sources):
    wanted = { (size,sha):name for name,(size,sha) in ROMS.items() }
    sizes = { size for size,_ in ROMS.values() }
    found = set()
    for source in sources:
        for where,size,read in Files(source):
            if size not in sizes: continue
            data = read()
            key = (size,hashlib.sha256(data).hexdigest())
            name = wanted.get(key)
            if name is None or name in found: continue
            os.makedirs(TARGET,exist_ok = True)
            with open(os.path.join(TARGET,name),"wb") as f: f.write(data)
            found.add(name);print("{0} : {1}".format(name,where))
    missing = [name for name in ROMS if name not in found]
    if missing: sys.exit("Not found : " + ", ".join(missing))
    print("They are in {0}".format(os.path.normpath(TARGET)))

if __name__ == "__main__":
    if len(sys.argv) < 2: sys.exit("usage : getroms.py <directory or .zip> [...]")
    Main(sys.argv[1:])
