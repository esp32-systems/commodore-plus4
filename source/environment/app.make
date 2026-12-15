# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      app.make
#       Purpose :   Building an application for the PC and for the board
#       Date :      13th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       An application's Makefile is :
#
#           include ../../environment/system.make
#           APPNAME = <name>
#           include $(ENVDIR)app.make
#
#       and can set, before the second include :
#
#           GENERATED   files made before either build (with rules of its own), such as
#                       the ROMs as C
#           RUNARGS     options for "make run"
#
#       Its targets :
#
#           make pc         the PC version, built in build/pc, copied to <root>/build/<name>
#           make run        that, run with the storage in source/storage (ARGS adds options)
#           make board      the board version, built in build/board
#           make upload     that, flashed to the board on PORT
#           make serial     the board's log
#           make clean      remove build/
#
# *******************************************************************************************

APPDIR := $(CURDIR)
PCBUILD := $(APPDIR)/build/pc
BOARDBUILD := $(APPDIR)/build/board
STORAGE := $(SOURCEDIR)storage

.PHONY: pc run board upload serial clean prepare

# *******************************************************************************************
#
#                       The PC version : CMake, with SDL3 (environment/pc)
#
# *******************************************************************************************

pc: $(GENERATED)
	$(CMAKE) $(CMAKEGENERATOR) -S $(call NATIVEPATH,$(ENVDIR)pc) -B $(call NATIVEPATH,$(PCBUILD)) \
		-DSOURCEDIR=$(call NATIVEPATH,$(SOURCEDIR)) -DAPPDIR=$(call NATIVEPATH,$(APPDIR)) -DAPPNAME=$(APPNAME) >/dev/null
	$(MAKE) -C $(PCBUILD) --no-print-directory -j8
	mkdir -p $(ROOTDIR)build
	cp $(PCBUILD)/$(APPNAME)$(EXE) $(ROOTDIR)build/$(APPNAME)$(EXE)

run: pc
	mkdir -p $(STORAGE)
	$(ROOTDIR)build/$(APPNAME)$(EXE) -storage $(STORAGE) $(RUNARGS) $(ARGS)

# *******************************************************************************************
#
#               The board version : the PlatformIO project in environment/board
#
# *******************************************************************************************
#
#       The one PlatformIO project builds every application : this application's directory
#       is its source (the ESP-IDF main component) and its build goes in build/board.
#
#       PlatformIO only runs CMake again when a CMakeLists.txt it knows changes, so a source
#       file added to the library would not be built. "prepare" keeps a fingerprint of the
#       library's and the application's files, and removes the CMake cache when it changes.
#       It also removes the sdkconfig made from sdkconfig.defaults when that is newer.
#
SDKCONFIG := $(ENVDIR)board/sdkconfig.p4
PIOENV = APPNAME=$(APPNAME) PLATFORMIO_SRC_DIR=$(call NATIVEPATH,$(APPDIR)) PLATFORMIO_BUILD_DIR=$(call NATIVEPATH,$(BOARDBUILD))
PIORUN = $(PIOENV) $(PIO) run -d $(call NATIVEPATH,$(ENVDIR)board)

prepare: $(GENERATED)
	mkdir -p $(BOARDBUILD)
	$(PYTHON) $(ENVDIR)fingerprint.py $(SOURCEDIR)library $(APPDIR) >$(BOARDBUILD)/fingerprint.new
	if ! cmp -s $(BOARDBUILD)/fingerprint.new $(BOARDBUILD)/fingerprint ; then rm -f $(BOARDBUILD)/p4/CMakeCache.txt ; fi
	mv $(BOARDBUILD)/fingerprint.new $(BOARDBUILD)/fingerprint
	if [ $(ENVDIR)board/sdkconfig.defaults -nt $(SDKCONFIG) ]; then rm -f $(SDKCONFIG) ; fi

board: prepare
	$(PIORUN)

upload: prepare
	$(PIORUN) -t upload --upload-port $(PORT)

serial:
	$(SERIAL_MONITOR)

clean:
	rm -rf build $(GENERATED)
