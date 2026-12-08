/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, OpenGRADD contributors */
/* Copyright (c) 2026, Banana Video contributors */
#define INCL_DOSFILEMGR
#define INCL_DOSDEVICES
#define INCL_DOSDEVIOCTL
#include <os2.h>
#include "bv_vman.h"

/* SPEC 10.2: OEMHLP$, category 0x80, function 0x0B, byte-packed packets. */
#pragma pack(push, 1)
typedef struct { BV_U8 sub; } QP;
typedef struct { BV_U8 rc, mech, major, minor, lastBus; } QD;
typedef struct { BV_U8 sub; BV_U16 dev, ven; BV_U8 idx; } FDP;
typedef struct { BV_U8 sub; BV_U32 cls; BV_U8 idx; } FCP;
typedef struct { BV_U8 rc, bus, df; } FD;
typedef struct { BV_U8 sub, bus, df, reg, size; } RP;
typedef struct { BV_U8 rc; BV_U32 val; } RD;
#pragma pack(pop)

static int ioctl(void *parm, ULONG plen, void *data, ULONG dlen)
{
    HFILE h;
    ULONG act = 0, pl = plen, dl = dlen;
    APIRET rc;

    /* open read, deny-none */
    if (DosOpen("OEMHLP$", &h, &act, 0, 0, 0x01, 0x40, 0) != 0)
        return -1;
    rc = DosDevIOCtl(h, 0x80, 0x0B, parm, plen, &pl, data, dlen, &dl);
    DosClose(h);
    return rc ? -2 : 0;
}

int bv_pci_query(BV_U8 *mech, BV_U8 *major, BV_U8 *minor, BV_U8 *last)
{
    QP p; QD d;
    p.sub = 0; d.rc = 0xFF;
    if (ioctl(&p, sizeof p, &d, sizeof d)) return -1;
    if (d.rc) return d.rc;
    *mech = d.mech; *major = d.major; *minor = d.minor; *last = d.lastBus;
    return 0;
}

int bv_pci_find_class(BV_U32 cls, BV_U8 idx, BV_U8 *bus, BV_U8 *df)
{
    FCP p; FD d;
    p.sub = 2; p.cls = cls; p.idx = idx; d.rc = 0xFF;
    if (ioctl(&p, sizeof p, &d, sizeof d)) return -1;
    if (d.rc) return d.rc;
    *bus = d.bus; *df = d.df;
    return 0;
}

int bv_pci_find_device(BV_U16 ven, BV_U16 dev, BV_U8 idx, BV_U8 *bus, BV_U8 *df)
{
    FDP p; FD d;
    p.sub = 1; p.dev = dev; p.ven = ven; p.idx = idx; d.rc = 0xFF;
    if (ioctl(&p, sizeof p, &d, sizeof d)) return -1;
    if (d.rc) return d.rc;
    *bus = d.bus; *df = d.df;
    return 0;
}

int bv_pci_read(BV_U8 bus, BV_U8 df, BV_U8 reg, BV_U8 size, BV_U32 *value)
{
    RP p; RD d;
    p.sub = 3; p.bus = bus; p.df = df; p.reg = reg; p.size = size; d.rc = 0xFF; d.val = 0;
    if (ioctl(&p, sizeof p, &d, sizeof d)) return -1;
    if (d.rc) return d.rc;
    *value = d.val;
    return 0;
}
