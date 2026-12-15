// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ted_private.h
//      Purpose :   Between the TED's own files
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

// ted_registers.c's and ted_draw.c's.
void _TEDFlag(uint8_t flags);                                                       // Set IRQ flags
void _TEDDrawLine(void);                                                            // Draw the raster line now
// ted_sound.c's. tick is always fast cycles into the line.
void _TEDSoundReset(void);                                                          // Power on
void _TEDSoundTo(int tick);                                                         // Run the sound to here in the line
void _TEDSoundEndLine(void);                                                        // The line is done
void _TEDSoundWrite(uint8_t reg,uint8_t value,int tick);                            // $FF0E-$FF12 written
