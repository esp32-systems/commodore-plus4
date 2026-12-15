# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      system.make
#       Purpose :   The host : its operating system, its tools and the board's port
#       Date :      13th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       Included first by every application's Makefile. Any of the settings below can be
#       given on the command line or in the environment instead (make upload PORT=/dev/ttyACM1).
#
# *******************************************************************************************

ENVDIR := $(dir $(realpath $(lastword $(MAKEFILE_LIST))))
SOURCEDIR := $(realpath $(ENVDIR)..)/
ROOTDIR := $(realpath $(SOURCEDIR)..)/

ifeq ($(OS),Windows_NT)
HOST := windows
else
HOST := $(shell uname -s | tr A-Z a-z)
endif

PYTHON ?= python3
PIO ?= pio
CMAKE ?= cmake

ifeq ($(HOST),darwin)
PORT ?= $(firstword $(wildcard /dev/cu.usbmodem*))
else ifeq ($(HOST),windows)
PORT ?= COM3
else
PORT ?= /dev/ttyACM0
endif
SERIAL_MONITOR ?= $(PIO) device monitor --port $(PORT) --baud 115200

#
#       On Windows (MSYS2) CMake and PlatformIO want C:/... paths, not /c/..., and the PC
#       version is an .exe.
#
ifeq ($(HOST),windows)
NATIVEPATH = $(shell cygpath -m $(1))
CMAKEGENERATOR = -G "MSYS Makefiles"
EXE = .exe
else
NATIVEPATH = $(1)
CMAKEGENERATOR =
EXE =
endif

ifndef VERBOSE
.SILENT:
endif
