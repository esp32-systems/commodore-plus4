include ../../environment/system.make
APPNAME = c264

#
#       The ROMs, built in as C arrays (roms.c, made here, not kept).
#
ROMDIR = $(SOURCEDIR)roms/
ROMS = rom_kernalPAL=$(ROMDIR)kernal-318004-05.bin rom_kernalNTSC=$(ROMDIR)kernal-318005-05.bin \
       rom_basic=$(ROMDIR)basic-318006-01.bin \
       rom_3plus1lo=$(ROMDIR)3plus1-317053-01.bin rom_3plus1hi=$(ROMDIR)3plus1-317054-01.bin
GENERATED = roms.c

roms.c: $(SOURCEDIR)scripts/bin2c.py $(wildcard $(ROMDIR)*.bin) Makefile
	$(PYTHON) $(SOURCEDIR)scripts/bin2c.py $@ $(ROMS)

include $(ENVDIR)app.make
