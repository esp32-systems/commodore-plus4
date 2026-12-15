// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      storage_private.h
//      Purpose :   Storage : between its shared part and its board or PC part
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

// The board and the PC each have their own of these.
const char *_STGRoot(void);                                                         // The host's path to the top of the card
bool _STGMount(void);                                                               // Make it ready : true if there is one
