# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Tests the 7501 core on the PC : "make test" at the top runs this
#       Date :      13th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       The tests are downloaded once, into the top level build/ :
#           Klaus Dormann's 6502 functional test (github.com/Klaus2m5/6502_65C02_functional_tests)
#           Tom Harte's single step tests (github.com/SingleStepTests/65x02), about 150MB
#
#       make            both
#       make klaus      just the functional test (quick)
#       make irq        just the interrupt test
#       make disassembler  just the disassembler's
#
# *******************************************************************************************

include ../../../environment/system.make

TESTDIR = $(ROOTDIR)build/cpu-tests/
HARNESS = $(TESTDIR)harness
KLAUS = $(TESTDIR)6502_functional_test.bin
KLAUS_URL = https://raw.githubusercontent.com/Klaus2m5/6502_65C02_functional_tests/7954e2dbb49c469ea286070bf46cdd71aeb29e4b/bin_files/6502_functional_test.bin
KLAUS_SUCCESS = 3469

all: klaus irq disassembler harte

klaus: $(HARNESS) $(KLAUS)
	$(HARNESS) klaus $(KLAUS) $(KLAUS_SUCCESS)

irq: $(HARNESS)
	$(HARNESS) irq

disassembler: $(HARNESS)
	$(HARNESS) disassembler

harte: $(HARNESS)
	$(PYTHON) harte.py $(TESTDIR)harte
	$(HARNESS) harte $(TESTDIR)harte/*.bin

$(HARNESS): harness.c ../include/cpu7501_execute.h ../include/cpu7501.h $(wildcard ../src/*.c)
	mkdir -p $(TESTDIR)
	$(CC) -O2 -Wall -Werror -I../include -o $@ harness.c ../src/*.c

$(KLAUS):
	mkdir -p $(TESTDIR)
	curl -sfL -o $@ $(KLAUS_URL)

.PHONY: all klaus irq disassembler harte
