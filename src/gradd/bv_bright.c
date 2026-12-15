/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
/*
 * Panel brightness and screen off on Skylake with a Sunrise Point companion chip (see bv_bright.h).
 * Brightness is the duty cycle (low half of BLC_PWM_PCH_CTL2). Off also clears the PWM enable bit
 * of BLC_PWM_PCH_CTL1; the panel itself stays powered. Register layout and order from the MIT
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
#define PWM_ON    0x80000000UL
#define GRACE     25          /* polls after switching off before the pointer counts */

static volatile BV_U32 *duty;
static volatile BV_U32 *enable;
static BV_Bright *block;        /* address valid in the driver's own process only */
/* the DLL data is shared: these two are seen by every process */
static volatile BV_U32 ready, offWanted;
static BV_U32 isOff, savedDuty, polls, offEvents, offPointer;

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
    enable = mmio + PCH_CTL1 / 4;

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
    block->power = 0;
    block->flip = 0;
    block->flipped = 0;
    block->current = percent();
    block->magic = BV_BRIGHT_MAGIC;
    ready = 1;
    bv_note3("bright: ready, percent, register", block->current, *duty, 0);
}

static void light(int on)
{
    if (on) {
        *duty = savedDuty;
        *enable |= PWM_ON;
    } else {
        savedDuty = *duty;
        *duty = savedDuty & 0xFFFF0000UL;
        *enable &= ~PWM_ON;
    }
}

BV_U32 BV_API BananaDpms(BV_U32 cmd, BV_U32 *data)
{
    if (!ready || !data) return 1;
    if (cmd == 0) { *data = 7; return 0; }
    if (cmd == 1) { offWanted = *data != 0; return 0; }
    return 1;
}

int bv_bright_flip(BV_U32 flipped)
{
    BV_U32 ask;

    if (!block || !block->flip) return 0;
    ask = block->flip;
    block->flip = 0;
    if (ask == 2) return flipped != 0;          /* wants it upright */
    if (ask == 3) return flipped == 0;          /* wants it upside down */
    return 1;
}

void bv_bright_setflipped(BV_U32 flipped)
{
    if (block) block->flipped = flipped;
}

void bv_bright_poll(BV_U32 events, BV_U32 pointer)
{
    BV_U32 want, power;

    if (!block) return;
    power = block->power;
    if (power) offWanted = power == BV_POWER_OFF;
    want = block->request;
    if (want) offWanted = 0;                       /* a brightness request always lights the screen */

    if (isOff) {                                   /* safety nets, whoever switched it off */
        if (polls < GRACE) {
            polls++;
            offEvents = events;
            offPointer = pointer;
        } else if (events != offEvents || pointer != offPointer) {
            offWanted = 0;
        }
    }
    if (offWanted != isOff) {
        isOff = offWanted;
        polls = 0;
        offEvents = events;
        offPointer = pointer;
        light(!isOff);
        bv_note3("bright: screen off", isOff, *duty, *enable);
    }
    if (power) block->power = 0;
    if (want) {
        set(want);
        block->current = percent();
        block->request = 0;
    }
}
