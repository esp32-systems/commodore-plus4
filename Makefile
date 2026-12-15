# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Top level : builds one application, or all of them
#       Date :      13th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       One application (APP=<name>, c264 if not given) :
#
#           make                the PC version (SDL3), as build/<app>
#           make board          the board version (ESP32-P4-PC), compiled only
#           make upload         the board version, compiled and flashed
#           make serial         the board's log
#
#       Every application in source/apps :
#
#           make pcs            the PC versions
#           make boards         the board versions
#           make clean          remove every build (not the downloads in build/)
#           make list           the applications
#
#       Tests :
#
#           make test           the CPU tests (downloaded once, into build/), then the machine's
#
# *******************************************************************************************

APPS := $(sort $(patsubst source/apps/%/Makefile,%,$(wildcard source/apps/*/Makefile)))
APP ?= c264

.PHONY: pc board upload serial pcs boards clean list test

pc:
	$(MAKE) -C source/apps/$(APP) pc

board:
	$(MAKE) -C source/apps/$(APP) board

upload:
	$(MAKE) -C source/apps/$(APP) upload

serial:
	$(MAKE) -C source/apps/$(APP) serial

pcs boards:
	@for app in $(APPS); do \
		echo "==== $$app ====" ; \
		$(MAKE) -C source/apps/$$app $(patsubst %s,%,$@) || exit 1 ; \
	done

clean:
	@for app in $(APPS); do $(MAKE) -C source/apps/$$app clean ; rm -f build/$$app build/$$app.exe ; done

list:
	@for app in $(APPS); do echo $$app ; done

test:
	$(MAKE) -C source/library/cpu7501/test
	$(MAKE) pc APP=c264
	python3 source/apps/c264/test/machine.py build/c264
