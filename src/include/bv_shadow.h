/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
#ifndef BV_SHADOW_H
#define BV_SHADOW_H
#include "bv.h"

/*
 * Optional shadow framebuffer (SET BANANA_SHADOW=1, or a copy interval in ms from 5 to 200).
 * INITPROC hands out a copy of the screen in system memory; drawing and screen-to-screen copies
 * then happen in cached memory, and a thread sends what changed to the real framebuffer.
 */

/* Pure function (bv_sync.c): send the changed part of every line of shadow to screen, keeping
   ref as the record of what was sent. full != 0 sends everything. Returns the bytes written. */
BV_U32 bv_shadow_sync(const BV_U32 *shadow, BV_U32 *ref, BV_U32 *screen,
                      BV_U32 lineDwords, BV_U32 lines, int full);

/* Pure function (bv_sync.c): the same for a screen turned by rotation (90 or 270) degrees. shadow
   and ref are width x height as ArcaOS sees it; screen is height x width, screenDwords per line.
   90: picture pixel (x, y) shows at screen column y, line width-1-x. 270: column height-1-y,
   line x. Returns the bytes written. */
#define BV_TURN_BAND 16
BV_U32 bv_shadow_sync_turned(const BV_U32 *shadow, BV_U32 *ref, BV_U32 *screen, BV_U32 width,
                             BV_U32 height, BV_U32 screenDwords, BV_U32 rotation, int full);

/* Ring 3, from INITPROC. vram is the calling process's framebuffer mapping. Returns the address
   to hand out instead of it, or 0 (feature off or unavailable). */
/* stride, width, height describe the real screen; rotation is 0, 90 or 270. reserve: bytes to
   allocate if larger than that screen, so that the size can change later. */
BV_U8 *bv_shadow_attach(BV_U8 *vram, BV_U32 stride, BV_U32 width, BV_U32 height, BV_U32 rotation,
                        BV_U32 reserve);
/* Another picture size (unturned screens only, within what was reserved); sends everything. */
void bv_shadow_size(BV_U32 stride, BV_U32 height);
/* A new real screen size, picture turned by rotation (0, 90, 270); clears the picture and sends everything. */
void bv_shadow_turn(BV_U32 rotation, BV_U32 width, BV_U32 height);

/* Marks a pixel of the shadow whose screen content is somebody else's. Drawing leaves the unused
   top byte of a pixel 0, so a real pixel never equals it. It is never sent to the screen. */
#define BV_SHADOW_FOREIGN 0xA5000000UL

/* Ring 3, from REQUESTHW (pin: HWREQIN). DIVE draws on the real screen, past the shadow. The
   acquire names the screen rectangles about to change; on release they are marked foreign in
   the shadow (no slow reading of video memory), so that whatever the desktop draws there later
   counts as a change and is sent. Requests without rectangles (the software renderer's) are
   ignored. Until redrawn, reading such an area through the shadow gives black. */
void bv_shadow_direct(const void *pin);

/* Ring 3: wait about ms milliseconds. DosSleep rounds up to 32 ms on the target; TIMER0.SYS
   (part of ArcaOS) does not. *timer must be 0 on the first call and belongs to one thread. */
void bv_wait_ms(BV_U32 *timer, BV_U32 ms);

/* Ring 3: one line in BANANA_LOG, text and three hex values. */
void bv_note3(const char *what, BV_U32 a, BV_U32 b, BV_U32 c);

/* Ring 3, from SETMODE: the screen may hold something else now, send everything again. */
void bv_shadow_resend(void);

#endif
