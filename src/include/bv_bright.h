/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
#ifndef BV_BRIGHT_H
#define BV_BRIGHT_H
#include "bv.h"

/*
 * Panel brightness (BANANAHW only). The driver owns the register; a program asks through a block
 * of named shared memory that the driver creates.
 */
#define BV_BRIGHT_NAME   "\\SHAREMEM\\BANANA.BRIGHT"
#define BV_BRIGHT_MAGIC  0x54524256UL    /* "VBRT" */
#define BV_BRIGHT_LOWEST 10              /* percent: never dark */

typedef struct {
    BV_U32 magic;
    volatile BV_U32 request;             /* percent to set; the driver clears it when done */
    volatile BV_U32 current;             /* percent in effect */
} BV_Bright;

/* Driver side, ring 3, in the process that holds the register mapping. */
void bv_bright_start(volatile BV_U32 *mmio);
void bv_bright_poll(void);

#endif
