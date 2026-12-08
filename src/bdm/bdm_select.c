/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
/*
 * Backend choice at INIT (ring 3). A BANANA_FB setting is an explicit order: use it, and fail if
 * it is invalid - never fall back to detection behind the user's back. Without it, detect.
 */
#define INCL_DOSMISC
#include <os2.h>
#include "bv.h"
#include "bv_fbconf.h"

const BV_Backend *bv_select_backend(void)
{
#ifdef BV_ALWAYS_FAIL
    return 0;           /* test build: INIT must fail cleanly */
#else
    PSZ value = 0;
    const BV_Backend *b;

    b = (DosScanEnv(BV_FB_ENVNAME, &value) == 0) ? &bv_backend_fb : &bv_backend_gen9;
    return b->probe() ? b : 0;
#endif
}
