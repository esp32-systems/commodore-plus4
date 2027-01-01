#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      machine.py
#       Purpose :   What belongs to the Plus/4 in control.py.
#       Date :      27th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       control.py is the same in every emulator. The settings, and what they do, are at its start.
#
# *******************************************************************************************
# *******************************************************************************************

import time
from control import *

NAME = "the Plus/4"
GREETING = "PLUS4CONTROL"
ROMS = "commodore-plus4"
HAS = "start try turbo sound regs type joy screen menu"
FRAME_RATE = 50
REGISTERS = ["PC","A","X","Y","SP","P"]
FLAGS = ("P","NV-BDIZC")
PLAYERS = { "1":"1","2":"2" }
JOYSTICK_WORD = "JOY"
DRIVES = { "8":"0","9":"1","10":"2","11":"3" }
START_DIRECTORY = "/software/commodore-plus4"
TYPING = None
MENU_COLUMNS = 44
MEMORIES = { "ram":("PEEKRAM","POKERAM","the RAM, even under the ROM and the chips") }

ALIASES.update({ "mount":"disk","disks":"disk","umount":"eject","peekram":"peek ram","pokeram":"poke ram","dostart":"try" }) # Old words for them

def InDrive(link,drive,name = None):
    if name is not None:
        if TakenOut(name): link.Command("UNMOUNT",drive)
        else: link.Command("MOUNT",drive,Name(name))
    return Text(link.Command("DISK",drive))

def Joystick(link,player,bits):
    link.Command("JOY",player,"{0:X}".format(bits))

def WaitTyped(link,timeout = 60):
    end = time.time() + timeout
    while link.Command("STATUS").split()[3] == "1":
        if time.time() > end: raise ControlError("Typing took too long")
        time.sleep(0.02)

def ScreenLines(link):
    codes = bytes.fromhex(link.Command("SCREEN"))
    def Character(c):
        c &= 0x7F
        return chr(c + 64) if c < 32 else chr(c) if c < 64 else chr(c + 32) if c < 96 else "."
    return [ "".join(Character(c) for c in codes[row * 40:row * 40 + 40]).rstrip() for row in range(25) ]

def Medium(name,text):                                                          # (It doesn't say what is in.)
    @Command(name + " <name | ->",text,"media",(1,1))
    def Change(link,storage,words,args):
        link.Command(name.upper(),*[ Name(w) for w in words if not TakenOut(w) ],timeout = 60)

Medium("tape","put in a tape, or take it out")
Medium("cart","put in a cartridge, or take it out")

def Simple(name,command,text,group = "machine"):
    @Command(name,text,group)
    def Send(link,storage,words,args):
        link.Command(*command.split())
        if name == "step": Run(link,[ "regs" ],args)

Simple("resetkey","RESET","press the reset button","input")
Simple("reset","POWER","turn it off and on")
Simple("play","PLAY 1","press the tape's PLAY","media")
Simple("stop-tape","PLAY 0","and STOP","media")
Simple("stop","STOP","stop in the debugger","memory")
Simple("go","GO","go on from the debugger","memory")
Simple("step","STEP","run one instruction, and show the registers","memory")

class Controller:                                                               # What the tests use
    def __init__(self,link):
        self.link,self.storage = link,Storage(link)

    def Disk(self,drive):
        return InDrive(self.link,Drive(str(drive)))

    def Mount(self,drive,image):
        InDrive(self.link,Drive(str(drive)),image)

    def Type(self,text,timeout = 60):
        TypeText(self.link,text,timeout)

    def WaitTyping(self,timeout = 60):
        WaitTyped(self.link,timeout)

    def WaitStopped(self,timeout = 60):
        end = time.time() + timeout
        while self.link.Command("STATUS").split()[4] == "0":
            if time.time() > end: raise ControlError("It hasn't stopped")
            time.sleep(0.02)

    def Registers(self):
        return dict(zip(REGISTERS,(int(v,16) for v in self.link.Command("REGS").split())))

    def Peek(self,address,count = 1,ram = False):
        return ReadMemory(self.link,address,count,"PEEKRAM" if ram else "PEEK")

    def Poke(self,address,data,ram = False):
        WriteMemory(self.link,address,data,"POKERAM" if ram else "POKE")

    def Screen(self):
        return ScreenLines(self.link)

    def Menu(self):                                                             # Its rows, and which is chosen, or None
        reply = self.link.Command("MENU").split()
        if not reply: return None
        text = bytes.fromhex(reply[1]).decode("latin-1")
        return [ text[i:i + MENU_COLUMNS] for i in range(0,len(text),MENU_COLUMNS) ],int(reply[0],16)

@Command("new <image> [name] [id]","make a new disk : .d64, .d71 or .d81","files",words = (1,3))
def NewCommand(link,storage,words,args):
    link.Command("NEWDISK",Name(words[0]),Name((words + ["DISK"])[1].upper()),Name((words + ["","","01"])[2 if len(words) == 3 else -1].upper()))

@Command("break [address]","stop in the debugger when the CPU gets there ; none : never","memory",words = (0,1))
def BreakCommand(link,storage,words,args):
    link.Command("BREAK",*["{0:X}".format(Number(w)) for w in words])
