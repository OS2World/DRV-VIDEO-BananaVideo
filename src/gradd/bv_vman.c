/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, OpenGRADD contributors */
/* Copyright (c) 2026, Banana Video contributors */
#define INCL_DOSMODULEMGR
#define INCL_DOSMEMMGR
#define INCL_DOSERRORS
#include <os2.h>
#include "bv_vman.h"

static void *pfn[16];       /* indexed by the VMAN ordinal */
static int   loaded;

static const struct { const char *name; ULONG ord; } helpers[] = {
    { "VHAllocMem", 2 }, { "VHFreeMem", 3 }, { "VHPhysToVirt", 4 },
    { "VHGetVRAMInfo", 5 }, { "VHLockMem", 6 }, { "VHUnLockMem", 7 },
    { "VHMapVRAM", 8 }, { "VHSetMTRR", 14 }
};

int bv_vman_load(void)
{
    HMODULE h = 0;
    char err[64];
    unsigned i;
    PFN p;

    if (loaded)
        return 1;
    /* DosQueryModuleHandle gave a handle that DosQueryProcAddr rejected (rc 6) when
     * VMAN was not already loaded by us; always load explicitly instead. */
    if (DosLoadModule((PSZ)err, sizeof err, "VMAN", &h) != 0)
        return 0;
    for (i = 0; i < sizeof helpers / sizeof helpers[0]; i++) {
        p = 0;
        if (DosQueryProcAddr(h, 0, (PSZ)helpers[i].name, &p) != 0 &&
            DosQueryProcAddr(h, helpers[i].ord, 0, &p) != 0)
            p = 0;
        pfn[i] = (void *)p;
    }
    loaded = 1;
    return pfn[0] != 0;
}

#define H_ALLOC 0
#define H_FREE  1
#define H_P2V   2
#define H_INFO  3
#define H_LOCK  4
#define H_MAP   6
#define H_MTRR  7

void *bv_VHAllocMem(BV_U32 n)
{
    if (!pfn[H_ALLOC]) return 0;
    return (void *)bv_regcall(pfn[H_ALLOC], n, 0, 0, 0);
}
BV_U32 bv_VHFreeMem(void *p)
{
    if (!pfn[H_FREE]) return BV_ERROR;
    return bv_regcall(pfn[H_FREE], (BV_U32)p, 0, 0, 0);
}
BV_U32 bv_VHPhysToVirt(BV_MemInfo *mi)
{
    if (!pfn[H_P2V]) return BV_ERROR;
    return bv_regcall(pfn[H_P2V], (BV_U32)mi, 0, 0, 0);
}
BV_U32 bv_VHMapVRAM(BV_U32 phys, BV_U32 len, BV_U8 **r3, BV_U8 **r0)
{
    if (!pfn[H_MAP]) return BV_ERROR;
    return bv_regcall(pfn[H_MAP], phys, len, (BV_U32)r3, (BV_U32)r0);
}
BV_U32 bv_VHGetVRAMInfo(BV_MemInfo *mi)
{
    if (!pfn[H_INFO]) return BV_ERROR;
    return bv_regcall(pfn[H_INFO], (BV_U32)mi, 0, 0, 0);
}
BV_U32 bv_VHLockMem(void *p, BV_U32 len, BV_U32 isData)
{
    if (!pfn[H_LOCK]) return BV_ERROR;
    return bv_regcall(pfn[H_LOCK], (BV_U32)p, len, isData, 0);
}
BV_U32 bv_VHSetMTRR(void *in, BV_U32 flag)
{
    if (!pfn[H_MTRR]) return BV_ERROR;
    return bv_regcall(pfn[H_MTRR], (BV_U32)in, flag, 0, 0);
}

/*
 * Find the page-aligned extent of the memory object that contains `addr` (walk back to
 * the start of the region, forward to its end) and pin it with VHLockMem. SPEC 10.1: a
 * vendor sample locks its data (TRUE) and its code (FALSE) once at first init.
 * Returns VHLockMem's rc (or 0xFFFF0000 + step on a local failure); outStart and outLen
 * report what was locked.
 */
BV_U32 bv_lock_image(const void *addr, BV_U32 isData, BV_U32 *outStart, BV_U32 *outLen)
{
    ULONG cb = 0x10000000UL, fl = 0, cb2, fl2;
    BV_U32 s = (BV_U32)addr & ~0xFFFUL, e;

    *outStart = *outLen = 0;
    if (DosQueryMem((PVOID)s, &cb, &fl) != 0) return 0xFFFF0001UL;
    e = s + cb;
    for (;;) {
        if (s < 0x20000UL) break;
        cb2 = 0x10000000UL; fl2 = 0;
        if (DosQueryMem((PVOID)(s - 0x1000), &cb2, &fl2) != 0) break;
        if ((s - 0x1000) + cb2 != e || fl2 != fl) break;
        s -= 0x1000;
    }
    *outStart = s; *outLen = e - s;
    if (!bv_vman_load()) return 0xFFFF0002UL;
    return bv_VHLockMem((void *)s, e - s, isData);
}
