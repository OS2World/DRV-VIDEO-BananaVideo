/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, OpenGRADD contributors */
/* Copyright (c) 2026, Banana Video contributors */
#ifndef BV_VMAN_H
#define BV_VMAN_H
#include "bv.h"

/*
 * Register-convention wrappers for the VMAN helpers (SPEC 10.1).
 * Arguments are passed in EAX, EDX, ECX and ALSO pushed (arg 1 at lowest address);
 * the caller pops them.
 */
int    bv_vman_load(void);                       /* 1 on success; resolves all helpers */
void  *bv_VHAllocMem(BV_U32 bytes);              /* NULL on failure */
BV_U32 bv_VHFreeMem(void *p);
BV_U32 bv_VHPhysToVirt(BV_MemInfo *mi);
BV_U32 bv_VHMapVRAM(BV_U32 phys, BV_U32 len, BV_U8 **ring3, BV_U8 **ring0);
BV_U32 bv_VHGetVRAMInfo(BV_MemInfo *mi);
BV_U32 bv_VHLockMem(void *p, BV_U32 len, BV_U32 isData);
BV_U32 bv_VHSetMTRR(void *in, BV_U32 flag);

/* Test aid: call a system-linkage entry through a hand-written stub and report
 * the stack pointer before the pushes and after the call returns (before the
 * caller cleans up). before - after == 16 proves the callee did not pop. */
BV_U32 bv_syscall4(void *fn, BV_U32 a, BV_U32 b, BV_U32 c, BV_U32 d, BV_U32 *espPair);

/* Pin the memory object containing addr (code: isData 0, data: 1). */
BV_U32 bv_lock_image(const void *addr, BV_U32 isData, BV_U32 *outStart, BV_U32 *outLen);

/* Section 10.2: PCI through OEMHLP$. All return 0 on success. */
int bv_pci_query(BV_U8 *mech, BV_U8 *major, BV_U8 *minor, BV_U8 *lastBus);
int bv_pci_find_class(BV_U32 classCode, BV_U8 index, BV_U8 *bus, BV_U8 *devfunc);
int bv_pci_find_device(BV_U16 vendor, BV_U16 device, BV_U8 index, BV_U8 *bus, BV_U8 *devfunc);
int bv_pci_read(BV_U8 bus, BV_U8 devfunc, BV_U8 reg, BV_U8 size, BV_U32 *value);

/* ---- inline-assembly stubs (Open Watcom #pragma aux) ---- */
/*
 * Push the four arguments (arg 1 ends up at the lowest address), keep the first
 * three also in EAX/EDX/ECX, call through ESI, pop. The stack arguments are
 * harmless for helpers with fewer parameters because the caller removes them.
 */
extern BV_U32 bv_regcall(void *fn, BV_U32 a, BV_U32 b, BV_U32 c, BV_U32 d);
#pragma aux bv_regcall = \
    "push edi" \
    "push ecx" \
    "push edx" \
    "push eax" \
    "call esi" \
    "add esp,10h" \
    parm [esi] [eax] [edx] [ecx] [edi] \
    value [eax] \
    modify [eax ebx ecx edx esi edi];

/*
 * System-linkage call stub with stack bookkeeping. espPair[0] = ESP before the
 * pushes, espPair[1] = ESP right after the call returned.
 */
extern BV_U32 bv_syscall4(void *fn, BV_U32 a, BV_U32 b, BV_U32 c, BV_U32 d, BV_U32 *espPair);
#pragma aux bv_syscall4 = \
    "mov [ebx],esp" \
    "push edi" \
    "push ecx" \
    "push edx" \
    "push eax" \
    "call esi" \
    "mov [ebx+4],esp" \
    "add esp,10h" \
    parm [esi] [eax] [edx] [ecx] [edi] [ebx] \
    value [eax] \
    modify [eax ebx ecx edx esi edi];

#endif
