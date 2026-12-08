/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
/*
 * Panel brightness on Skylake with a Sunrise Point companion chip (see bv_bright.h).
 * Only the duty cycle (low half of BLC_PWM_PCH_CTL2) is written. Register layout from the MIT
 * i915 files intel_backlight_regs.h and intel_backlight.c.
 */
#define INCL_DOSMEMMGR
#define INCL_DOSMISC
#include <os2.h>
#include "bv.h"
#include "bv_vman.h"
#include "bv_shadow.h"
#include "bv_bright.h"

#define PCH_CTL1  0xC8250     /* bit 31 = PWM enabled */
#define PCH_CTL2  0xC8254     /* high half = period, low half = duty */

static volatile BV_U32 *duty;
static BV_Bright *block;

static BV_U32 percent(void)
{
    BV_U32 v = *duty, max = v >> 16;
    return max ? ((v & 0xFFFF) * 100 + max / 2) / max : 0;
}

static void set(BV_U32 want)
{
    BV_U32 max = *duty >> 16;

    if (want < BV_BRIGHT_LOWEST) want = BV_BRIGHT_LOWEST;
    if (want > 100) want = 100;
    if (max) *duty = (max << 16) | ((max * want + 50) / 100);
}

void bv_bright_start(volatile BV_U32 *mmio)
{
    BV_U32 isa = 0, v, want = 0;
    PSZ env = 0;
    PVOID mem = 0;

    if (bv_pci_read(0, 0xF8, 0, 4, &isa) || (isa & 0xFF00FFFFUL) != 0x9D008086UL) {
        bv_note3("bright: unsupported companion chip", isa, 0, 0);
        return;
    }
    v = mmio[PCH_CTL2 / 4];
    if (!(mmio[PCH_CTL1 / 4] & 0x80000000UL) || !(v >> 16) || (v & 0xFFFF) > (v >> 16)) {
        bv_note3("bright: unexpected registers", mmio[PCH_CTL1 / 4], v, 0);
        return;
    }
    duty = mmio + PCH_CTL2 / 4;

    if (DosScanEnv((PSZ)"BANANA_BRIGHT", &env) == 0 && env) {
        while (*env >= '0' && *env <= '9' && want < 1000) want = want * 10 + (*env++ - '0');
        if (want) set(want);
    }
    if (DosAllocSharedMem(&mem, (PSZ)BV_BRIGHT_NAME, 4096, PAG_COMMIT | PAG_READ | PAG_WRITE) != 0) {
        bv_note3("bright: no shared memory", 0, 0, 0);
        return;
    }
    block = (BV_Bright *)mem;
    block->request = 0;
    block->current = percent();
    block->magic = BV_BRIGHT_MAGIC;
    bv_note3("bright: ready, percent, register", block->current, *duty, 0);
}

void bv_bright_poll(void)
{
    BV_U32 want;

    if (!block) return;
    want = block->request;
    if (want) {
        set(want);
        block->current = percent();
        block->request = 0;
    }
}
