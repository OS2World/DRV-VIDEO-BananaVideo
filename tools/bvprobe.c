/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
/*
 * bvprobe - READ-ONLY. Shows what BANANAGD would find on this machine: the display controllers,
 * and the framebuffer detected by the same code the driver runs at INIT.
 * Exit code 0 if a usable framebuffer was found.
 */
#include <os2.h>
#include <stdio.h>
#include "bv.h"
#include "bv_vman.h"
#include "bv_gen9.h"

static const char *why(int rc)
{
    switch (rc) {
    case BV_G9E_DISABLED: return "plane 1 of pipe A is off";
    case BV_G9E_TILED:    return "the surface is tiled";
    case BV_G9E_FORMAT:   return "the surface is not 32-bit XRGB";
    case BV_G9E_ROTATED:  return "the plane is rotated or panned";
    case BV_G9E_SIZE:     return "the plane does not cover the screen";
    case BV_G9E_STRIDE:   return "impossible stride";
    case BV_G9E_APERTURE: return "aperture address unusable";
    case BV_G9D_NODEVICE: return "no supported Intel GPU";
    case BV_G9D_PCI:      return "PCI configuration unreadable or memory decoding off";
    case BV_G9D_MAP:      return "cannot map the registers";
    default:              return "unknown";
    }
}

int main(void)
{
    BV_U8 bus, df;
    BV_U32 v;
    BV_ModeInfo m;
    BV_Gen9Regs r = { 0, 0, 0, 0, 0, 0 };
    int i, rc;

    for (i = 0; i < 8 && bv_pci_find_class(0x030000UL, (BV_U8)i, &bus, &df) == 0; i++)
        if (bv_pci_read(bus, df, 0, 4, &v) == 0)
            printf("display controller %u:%u.%u  %04lX:%04lX\n", bus, df >> 3, df & 7, v & 0xFFFF, v >> 16);
    if (!i) printf("no display controller found through OEMHLP$\n");

    rc = bv_gen9_detect(&m, &r);
    if (rc < BV_G9D_NODEVICE)
        printf("registers: PIPESRC=%08lX CTL=%08lX STRIDE=%08lX SIZE=%08lX SURF=%08lX OFFSET=%08lX\n",
               r.pipeSrc, r.planeCtl, r.planeStride, r.planeSize, r.planeSurf, r.planeOffset);
    if (rc != BV_G9E_OK) {
        printf("NOT DETECTED: %s (code %d)\n", why(rc), rc);
        return 1;
    }
    printf("DETECTED: %lux%lu x32, stride %lu, framebuffer %08lX\n", m.width, m.height, m.bytesPerLine, m.vramPhys);
    printf("the same, as a manual setting:  SET BANANA_FB=0x%08lX,%lu,%lu,32,%lu,%.4s\n",
           m.vramPhys, m.width, m.height, m.bytesPerLine, (const char *)&m.pixelFormat);
    return 0;
}
