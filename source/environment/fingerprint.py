# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      fingerprint.py
#       Purpose :   Print a fingerprint of the files the board's build is made from
#       Date :      13th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 fingerprint.py <directory> ...
#
#       The fingerprint is a hash of the path of every source file under the directories,
#       and of the contents of the build's own files (CMakeLists.txt, idf_component.yml,
#       *.cmake, *.lf) : it changes when a source is added, removed or renamed, or the build
#       is changed, which is when CMake must be run again. app.make compares it with the
#       last one.
#
# *******************************************************************************************

import hashlib,os,sys

SOURCES = (".c",".h",".s",".S")
BUILDFILES = ("CMakeLists.txt","idf_component.yml",".cmake",".lf")

entries = []
for root in sys.argv[1:]:
    for directory,subdirectories,files in os.walk(root):
        # (What was built is not a source.)
        subdirectories[:] = sorted(d for d in subdirectories if d != "build")
        for name in sorted(files):
            path = os.path.join(directory,name)
            # Only a source's name counts, as make sees its contents change.
            if name.endswith(SOURCES):
                entries.append(os.path.relpath(path,root).replace("\\","/"))
            if name.endswith(BUILDFILES):
                entries.append(hashlib.sha1(open(path,"rb").read()).hexdigest())

print(hashlib.sha1("\n".join(entries).encode()).hexdigest())
