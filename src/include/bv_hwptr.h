/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
#ifndef BV_HWPTR_H
#define BV_HWPTR_H
#include "bv.h"

/*
 * Hardware pointer on the Gen9 cursor plane of pipe A (experimental build BANANAHW only).
 * The build claims MOVEPTR / SETPTR / SHOWPTR, so ArcaOS draws no pointer; a thread reads the
 * pointer position and moves the cursor plane. One shape, an arrow, so far.
 */
#define BV_CUR_IMAGE_OFFSET 0x00A00000UL   /* in the aperture, past the screen picture: two images */
#define BV_CUR_MAP_BYTES    (BV_CUR_IMAGE_OFFSET + 0x10000UL)

/* Ring 3, once, in a client process. mmio: the registers (BAR0); aperture: the framebuffer
   mapping of THIS process, starting at BAR2 and at least BV_CUR_MAP_BYTES long. */
/* width, height: the real screen; rotation (0, 90, 270): how the picture is turned on it. */
void bv_hwptr_start(volatile BV_U32 *mmio, BV_U8 *aperture, BV_U32 width, BV_U32 height,
                    BV_U32 rotation);

/* Another picture size on an unturned screen. */
void bv_hwptr_size(BV_U32 width, BV_U32 height);

/* Turn the picture (0, 90, 270) and use this real screen size from now on. */
void bv_hwptr_turn(BV_U32 rotation, BV_U32 width, BV_U32 height);

/* Ring 3, from SETPTR (pin: HWSETPTRIN): keeps the picture. Memory copies only. */
void bv_hwptr_shape(const void *pin);

/* The session notices VMAN sends with the EVENT command (values of gradd.h). */
#define BV_EVENT_FOREGROUND 1
#define BV_EVENT_BACKGROUND 2

/* Stores only: no system calls. Ring 3 only (the data page may be absent at ring 0). */
void bv_hwptr_event(BV_U32 event);

#endif
