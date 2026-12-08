/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, OpenGRADD contributors */
/* Copyright (c) 2026, Banana Video contributors */
/*
 * Backend "configured framebuffer": describes the linear framebuffer given in BANANA_FB
 * (format: bv_fbconf.h). It programs no hardware and accepts that one mode. The override
 * for machines the detection does not know, or gets wrong.
 */
#define INCL_DOSMISC
#include <os2.h>
#include "bv.h"
#include "bv_fbconf.h"

static BV_ModeInfo mode;
static BV_U32 haveMode;

/* Called during INIT. A missing or invalid setting means no framebuffer: INIT fails. */
static int fb_probe(void)
{
    PSZ value = 0;

    haveMode = 0;
    if (DosScanEnv(BV_FB_ENVNAME, &value) != 0) return 0;
    if (bv_fb_parse((const char *)value, &mode) != BV_FBE_OK) return 0;
    haveMode = 1;
    return 1;
}

static BV_U32 fb_modes(const BV_ModeInfo **list)
{
    *list = &mode;
    return haveMode;
}

static BV_U32 fb_setmode(BV_U32 id)
{
    /* nothing to program: the mode is already set */
    return (haveMode && id == BV_FB_MODEID) ? BV_OK : BV_ERR_BAD_PARAM;
}

const BV_Backend bv_backend_fb = { "config-fb", fb_probe, fb_modes, fb_setmode, 0 };
