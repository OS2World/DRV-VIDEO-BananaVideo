/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
#ifndef BV_BRIGHT_H
#define BV_BRIGHT_H
#include "bv.h"

/*
 * Panel brightness, screen off and half turn (BANANAHW only). The driver owns the registers; a program asks
 * through a block of named shared memory that the driver creates, or, for screen off, through
 * the exported function BananaDpms.
 */
#define BV_BRIGHT_NAME   "\\SHAREMEM\\BANANA.BRIGHT"
#define BV_BRIGHT_MAGIC  0x54524256UL    /* "VBRT" */
#define BV_BRIGHT_LOWEST 10              /* percent: never dark */

#define BV_POWER_OFF 1
#define BV_POWER_ON  2

typedef struct {
    BV_U32 magic;
    volatile BV_U32 request;             /* percent to set; the driver clears it when done */
    volatile BV_U32 current;             /* percent in effect */
    volatile BV_U32 power;               /* BV_POWER_OFF or _ON; the driver clears it when done */
    volatile BV_U32 flip;                /* 1: turn the picture half a turn; 2: right way up; 3: upside down; cleared when done */
    volatile BV_U32 flipped;             /* 1 while the picture is upside down */
} BV_Bright;

/* Driver side, ring 3, in the process that holds the register mapping. */
void bv_bright_start(volatile BV_U32 *mmio);
/* events: count of session notices; pointer: the pointer position, packed. Either one changing
   while the screen is off switches it on again. Call about 25 times a second. */
void bv_bright_poll(BV_U32 events, BV_U32 pointer);
/* 1 when the picture must be turned half a turn now (flipped: how it is shown at the moment). */
int  bv_bright_flip(BV_U32 flipped);
void bv_bright_setflipped(BV_U32 flipped);

/*
 * Export 2 of BANANAHW.DLL, callable from any process (system linkage):
 *   cmd 0: *data = supported states (1 standby, 2 suspend, 4 off)
 *   cmd 1: set the state *data (0 on; any other value switches the backlight off)
 * Returns 0, or 1 if not possible.
 */
BV_U32 BV_API BananaDpms(BV_U32 cmd, BV_U32 *data);

#endif
