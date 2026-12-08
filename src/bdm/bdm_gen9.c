/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
/*
 * Backend "Intel Gen9", first stage: find the GPU, read the mode the firmware set and describe
 * its framebuffer. It writes no register, no PCI configuration and no video memory, and it
 * cannot change the mode.
 */
#include <os2.h>
#include "bv.h"
#include "bv_vman.h"
#include "bv_gen9.h"

/* PCI device ids that have been looked at. Others can use BANANA_FB. */
static const BV_U16 ids[] = { 0x1916 };

static BV_ModeInfo mode;
static BV_U32 haveMode;
BV_U8 *bv_gen9_mmio;        /* ring-3 address of the registers, once detected */
BV_U32 bv_gen9_surface;     /* offset of the screen picture in the aperture */

int bv_gen9_detect(BV_ModeInfo *out, BV_Gen9Regs *regs)
{
    BV_Gen9Regs r;
    BV_U8 bus, df, *r3 = 0, *r0 = 0;
    BV_U32 id, cmd, bar0lo, bar0hi, bar2lo, bar2hi;
    volatile BV_U32 *m;
    unsigned i;

    for (i = 0; i < sizeof ids / sizeof ids[0]; i++)
        if (bv_pci_find_device(0x8086, ids[i], 0, &bus, &df) == 0) break;
    if (i == sizeof ids / sizeof ids[0]) return BV_G9D_NODEVICE;

    if (bv_pci_read(bus, df, 0x00, 4, &id) || bv_pci_read(bus, df, 0x04, 4, &cmd) ||
        bv_pci_read(bus, df, 0x10, 4, &bar0lo) || bv_pci_read(bus, df, 0x14, 4, &bar0hi) ||
        bv_pci_read(bus, df, 0x18, 4, &bar2lo) || bv_pci_read(bus, df, 0x1C, 4, &bar2hi))
        return BV_G9D_PCI;
    if ((id & 0xFFFF) != 0x8086 || !(cmd & 2)) return BV_G9D_PCI;
    if ((bar0lo & 1) || bar0hi || !(bar0lo & ~0xFUL)) return BV_G9D_PCI;

    /* The mapping stays for the life of the system: VMAN has no unmap helper. */
    if (!bv_vman_load() || bv_VHMapVRAM(bar0lo & ~0xFUL, BV_G9_MAP_BYTES, &r3, &r0) || !r3)
        return BV_G9D_MAP;
    m = (volatile BV_U32 *)r3;
    r.pipeSrc     = m[BV_G9_PIPESRC_A / 4];
    r.planeCtl    = m[BV_G9_PLANE_CTL / 4];
    r.planeStride = m[BV_G9_PLANE_STRIDE / 4];
    r.planeSize   = m[BV_G9_PLANE_SIZE / 4];
    r.planeSurf   = m[BV_G9_PLANE_SURF / 4];
    r.planeOffset = m[BV_G9_PLANE_OFFSET / 4];
    if (regs) *regs = r;
    bv_gen9_mmio = r3;
    bv_gen9_surface = r.planeSurf & ~0xFFFUL;
    return bv_gen9_decode(&r, bar2lo, bar2hi, out);
}

static int gen9_probe(void)
{
    haveMode = bv_gen9_detect(&mode, 0) == BV_G9E_OK;
    return (int)haveMode;
}

static BV_U32 gen9_modes(const BV_ModeInfo **list)
{
    *list = &mode;
    return haveMode;
}

static BV_U32 gen9_setmode(BV_U32 id)
{
    /* only the mode that is already running */
    return (haveMode && id == mode.modeId) ? BV_OK : BV_ERR_BAD_PARAM;
}

const BV_Backend bv_backend_gen9 = { "intel-gen9", gen9_probe, gen9_modes, gen9_setmode, 0 };
