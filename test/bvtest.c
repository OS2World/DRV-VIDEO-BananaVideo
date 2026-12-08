/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, OpenGRADD contributors */
/* Copyright (c) 2026, Banana Video contributors */
/*
 * Console test: no display risk.
 *   bvtest wrap            - SPEC 10.1 register-convention wrappers (VMAN helpers)
 *   bvtest pci             - SPEC 10.2 PCI helper
 *   bvtest dll NAME [-p]   - load NAME.DLL, check exports, drive HWEntry through the
 *                            system-linkage stub (stack-cleanup proof); -p also runs
 *                            INITPROC (maps the framebuffer constant, never writes it)
 *   bvtest conf            - the BANANA_FB parser
 *   bvtest robust NAME     - bad arguments, bad ids, re-INIT, per-process mapping
 *   bvtest initfail NAME   - INIT of NAME.DLL must fail (no/bad BANANA_FB, or BANANAFL)
 *   bvtest all             - wrap, pci, conf, gen9, dll
 *   bvtest gen9            - the Gen9 register decode, with recorded values
 * `dll`, `robust` and `all` need  set BANANA_FB=0xE0000000,1024,768,32,4096
 * Prints PASS/FAIL/INFO lines; exit code = number of FAILs.
 */
#define INCL_DOSMODULEMGR
#define INCL_DOSPROCESS
#define INCL_DOSMEMMGR
#include <os2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bv.h"
#include "bv_vman.h"
#include "bv_gen9.h"
#include "bv_shadow.h"
#include "bv_shape.h"
#include "bv_scale.h"
#include "bv_fbconf.h"

static int fails;
#define CHECK(cond, what) do { if (cond) printf("PASS  %s\n", what); \
    else { printf("FAIL  %s\n", what); fails++; } } while (0)

static void t_wrap(void)
{
    BV_U8 *p, *r3 = 0, *r0 = 0;
    BV_MemInfo mi;
    BV_U32 rc, i;
    int ok;

    printf("-- wrappers (SPEC 10.1)\n");
    CHECK(bv_vman_load(), "VMAN helpers resolved");

    p = (BV_U8 *)bv_VHAllocMem(4096);
    CHECK(p != 0, "VHAllocMem(4096) returns memory (1 argument, register + stack)");
    if (p) {
        for (i = 0; i < 4096; i++) p[i] = (BV_U8)(i * 7);
        ok = 1;
        for (i = 0; i < 4096; i++) if (p[i] != (BV_U8)(i * 7)) ok = 0;
        CHECK(ok, "allocated memory is writable and holds data");
        rc = bv_VHFreeMem(p);
        printf("INFO  VHFreeMem rc=%lu\n", rc);
        CHECK(rc == 0, "VHFreeMem rc 0");
    }

    memset(&mi, 0, sizeof mi);
    mi.physAddr = 0xC0000; mi.length = 0x1000;
    rc = bv_VHPhysToVirt(&mi);
    printf("INFO  VHPhysToVirt rc=%lu virt=%08lX\n", rc, mi.virtAddr);
    CHECK(rc == 0 && mi.virtAddr != 0, "VHPhysToVirt(0xC0000) maps");
    if (rc == 0 && mi.virtAddr) {
        BV_U8 *v = (BV_U8 *)mi.virtAddr;
        printf("INFO  first bytes at 0xC0000: %02X %02X (expect 55 AA on a VGA ROM)\n", v[0], v[1]);
    }

    rc = bv_VHMapVRAM(0xC0000, 0x1000, &r3, &r0);
    printf("INFO  VHMapVRAM rc=%lu ring3=%08lX ring0=%08lX\n", rc, (BV_U32)r3, (BV_U32)r0);
    CHECK(rc == 0 && r3 && r0, "VHMapVRAM (4 arguments, 4th on the stack only) returns two pointers");
    CHECK(r3 != r0, "ring3 and ring0 pointers differ");
    if (rc == 0 && r3)
        printf("INFO  via ring3: %02X %02X\n", r3[0], r3[1]);

    memset(&mi, 0, sizeof mi);
    rc = bv_VHGetVRAMInfo(&mi);
    printf("INFO  VHGetVRAMInfo (outside a GRADD) rc=%lu (SPEC: 3 and zeros)\n", rc);
}

static void t_pci(void)
{
    BV_U8 mech, maj, min, last, bus, df;
    BV_U32 v = 0;
    int rc;

    printf("-- PCI via OEMHLP$ (SPEC 10.2)\n");
    rc = bv_pci_query(&mech, &maj, &min, &last);
    CHECK(rc == 0, "PCI query");
    if (rc == 0) printf("INFO  mechanism %u version %u.%02X last bus %u\n", mech, maj, min, last);
    rc = bv_pci_find_class(0x030000UL, 0, &bus, &df);
    CHECK(rc == 0, "find class 0x030000 index 0");
    if (rc == 0) {
        printf("INFO  bus %u devfunc %02X\n", bus, df);
        rc = bv_pci_read(bus, df, 0, 4, &v);
        CHECK(rc == 0, "read config reg 0");
        if (rc == 0) printf("INFO  vendor %04lX device %04lX\n", v & 0xFFFF, v >> 16);
        if (bv_pci_read(bus, df, 0x10, 4, &v) == 0) printf("INFO  BAR0 %08lX\n", v);
    }
}

/* The BANANA_FB parser, tested directly (no environment, no DLL). */
static void t_conf(void)
{
    static const struct { const char *text; int want; } c[] = {
        { "0xE0000000,1024,768,32,4096", BV_FBE_OK },
        { " 0xE0000000 , 800 , 600 , 16 , 1600 ", BV_FBE_OK },
        { "3758096384,640,480,24,1920", BV_FBE_OK },
        { "0xE0000000,640,480,15,1280,R555", BV_FBE_OK },
        { "0xE0000000,1024,768,32,4096,BGR4", BV_FBE_OK },
        { 0, BV_FBE_MISSING },
        { "", BV_FBE_MISSING },
        { "   ", BV_FBE_MISSING },
        { "0xE0000000,1024,768,32", BV_FBE_SYNTAX },
        { "0xE0000000,1024,768,32,4096,RGB4,1", BV_FBE_SYNTAX },
        { "0xE0000000,1024,768,32,4096x", BV_FBE_SYNTAX },
        { "0xE0000000 1024 768 32 4096", BV_FBE_SYNTAX },
        { "0x,1024,768,32,4096", BV_FBE_SYNTAX },
        { "-1,1024,768,32,4096", BV_FBE_SYNTAX },
        { "0x100000000,1024,768,32,4096", BV_FBE_SYNTAX },
        { "4294967296,1024,768,32,4096", BV_FBE_SYNTAX },
        { "0,1024,768,32,4096", BV_FBE_PHYS },
        { "0xE0000000,0,768,32,4096", BV_FBE_SIZE },
        { "0xE0000000,1024,16385,32,4096", BV_FBE_SIZE },
        { "0xE0000000,1024,768,8,1024", BV_FBE_BPP },
        { "0xE0000000,1024,768,12,4096", BV_FBE_BPP },
        { "0xE0000000,1024,768,32,4095", BV_FBE_STRIDE },
        { "0xE0000000,1024,768,32,262145", BV_FBE_STRIDE },
        { "0xE0000000,1024,768,32,4096,XXXX", BV_FBE_FORMAT },
        { "0xE0000000,1024,768,32,4096,R565", BV_FBE_FORMAT },
        { "0xE0000000,1024,768,32,4096,RG", BV_FBE_FORMAT },
        { "0x1000,16384,16384,32,262144", BV_FBE_RANGE },
        { "0xFFFFF000,1024,768,32,4096", BV_FBE_RANGE },
        { "0xFFFFF000,16,16,32,64", BV_FBE_OK }
    };
    BV_ModeInfo m;
    unsigned i;
    int rc, bad = 0;

    printf("-- BANANA_FB parser\n");
    for (i = 0; i < sizeof c / sizeof c[0]; i++) {
        memset(&m, 0x5A, sizeof m);
        rc = bv_fb_parse(c[i].text, &m);
        if (rc != c[i].want) {
            printf("FAIL  case %u '%s': got %d, wanted %d\n", i,
                   c[i].text ? c[i].text : "(null)", rc, c[i].want);
            fails++; bad++;
        } else if (rc != BV_FBE_OK && m.length != 0x5A5A5A5AUL) {
            printf("FAIL  case %u changed the output on error\n", i);
            fails++; bad++;
        }
    }
    printf("INFO  %u parser cases run, %d wrong\n", i, bad);

    bv_fb_parse("0xE0000000,1024,768,32,4096", &m);
    CHECK(m.length == 48 && m.modeId == 1 && m.width == 1024 && m.height == 768 &&
          m.bpp == 32 && m.bytesPerLine == 4096 && m.vramPhys == 0xE0000000UL &&
          m.pixelFormat == BV_PF_RGB4 && m.refreshHz == 0 && m.colors == 0x1000000UL &&
          m.totalVram == 0x300000UL && m.apertureSize == 0x300000UL, "parsed mode fields (32 bpp)");
    bv_fb_parse("0xE0000000,801,601,16,1602", &m);
    CHECK(m.pixelFormat == BV_PF_R565 && m.colors == 0x10000UL &&
          m.totalVram == ((1602UL * 601 + 0xFFF) & ~0xFFFUL), "16 bpp default format, size rounded to a page");
}

static void t_gen9(void);

/* A GRADD whose backend cannot start (no or bad BANANA_FB, or BANANAFL) must fail INIT. */
static void t_initfail(const char *name)
{
    HMODULE h = 0;
    char err[128];
    PFN entry = 0;
    BV_U32 esp[2], rc, id = 1;
    BV_InitIn in;
    BV_InitOut out;

    printf("-- INIT must fail: %s.DLL\n", name);
    if (DosLoadModule((PSZ)err, sizeof err, (PSZ)name, &h) ||
        DosQueryProcAddr(h, 0, "HWEntry", &entry)) { CHECK(0, "load"); return; }
    memset(&in, 0, sizeof in); in.length = sizeof in;
    memset(&out, 0, sizeof out);
    rc = bv_syscall4((void *)entry, 100, BV_CMD_INIT, (BV_U32)&in, (BV_U32)&out, esp);
    CHECK(rc == BV_ERROR && out.classCount == 0, "INIT returns BV_ERROR and reports no class");
    rc = bv_syscall4((void *)entry, 100, BV_CMD_SETMODE, (BV_U32)&id, 0, esp);
    CHECK(rc == BV_ERROR, "later commands are refused");
}

static void t_dll(const char *name, int initproc)
{
    HMODULE h = 0;
    char err[128];
    PFN entry = 0, byOrd = 0;
    BV_U32 esp[2], rc;
    BV_InitIn in;
    BV_InitOut out;
    BV_Caps caps;
    BV_U32 count = 0, sel, id;
    BV_ModeInfo modes[8];
    BV_InitProcOut pp;
    BV_U32 c;

    printf("-- dispatch through %s.DLL\n", name);
    CHECK(DosLoadModule((PSZ)err, sizeof err, (PSZ)name, &h) == 0, "DosLoadModule");
    if (!h) return;
    CHECK(DosQueryProcAddr(h, 0, "HWEntry", &entry) == 0 && entry, "export HWEntry by name");
    CHECK(DosQueryProcAddr(h, 1, 0, &byOrd) == 0 && byOrd == entry, "ordinal 1 is HWEntry");
    if (!entry) return;

    memset(&in, 0, sizeof in); in.length = sizeof in;
    memset(&out, 0, sizeof out);
    rc = bv_syscall4((void *)entry, 100, BV_CMD_INIT, (BV_U32)&in, (BV_U32)&out, esp);
    printf("INFO  INIT rc=%lu classCount=%lu len=%lu\n", rc, out.classCount, out.length);
    CHECK(esp[0] - esp[1] == 16, "system linkage: callee does not pop its arguments");
    CHECK(rc == BV_OK && out.classCount == 1, "INIT ok, 1 class");

    memset(&caps, 0, sizeof caps);
    rc = bv_syscall4((void *)entry, 100, BV_CMD_QUERYCAPS, 0, (BV_U32)&caps, esp);
    CHECK(rc == BV_OK && caps.length == 12 && caps.className &&
          strcmp(caps.className, "Base Function") == 0 && caps.flags == 0, "QUERYCAPS Base Function");
    rc = bv_syscall4((void *)entry, 101, BV_CMD_QUERYCAPS, 0, (BV_U32)&caps, esp);
    CHECK(rc == BV_ERROR, "QUERYCAPS with a foreign gid -> BV_ERROR");

    /* QUERYMODES: selector as value, and as pointer */
    rc = bv_syscall4((void *)entry, 100, BV_CMD_QUERYMODES, 1, (BV_U32)&count, esp);
    CHECK(rc == BV_OK && count == 1, "QUERYMODES count (selector by value)");
    sel = 1; c = 0;
    rc = bv_syscall4((void *)entry, 100, BV_CMD_QUERYMODES, (BV_U32)&sel, (BV_U32)&c, esp);
    CHECK(rc == BV_OK && c == 1, "QUERYMODES count (selector by pointer)");
    memset(modes, 0, sizeof modes);
    rc = bv_syscall4((void *)entry, 100, BV_CMD_QUERYMODES, 2, (BV_U32)modes, esp);
    CHECK(rc == BV_OK && modes[0].length == 48 && modes[0].width == 1024 &&
          modes[0].bytesPerLine == 4096 && modes[0].vramPhys == 0xE0000000UL && modes[1].length == 0,
          "QUERYMODES data (the configured mode, and only it)");
    printf("INFO  sizeof(ModeInfo)=%u sizeof(Caps)=%u\n", (unsigned)sizeof(BV_ModeInfo), (unsigned)sizeof(BV_Caps));
    CHECK(sizeof(BV_ModeInfo) == 48 && sizeof(BV_Caps) == 12 && sizeof(BV_PaletteInfo) == 20 &&
          sizeof(BV_ReqIn) == 16 && sizeof(BV_MemInfo) == 16, "structure sizes match SPEC 9");

    id = modes[0].modeId;
    rc = bv_syscall4((void *)entry, 100, BV_CMD_SETMODE, (BV_U32)&id, 0, esp);
    CHECK(rc == BV_OK, "SETMODE known id");
    id = 99;
    rc = bv_syscall4((void *)entry, 100, BV_CMD_SETMODE, (BV_U32)&id, 0, esp);
    CHECK(rc == BV_ERR_BAD_PARAM, "SETMODE unknown id -> BAD_PARAM");

    rc = bv_syscall4((void *)entry, 100, BV_CMD_PALETTE, 0, 0, esp);
    CHECK(rc == BV_UNSUPPORTED, "PALETTE without palettised mode -> UNSUPPORTED");

    for (c = 0; c < 25; c++) {
        BV_U32 want;
        if (c == BV_CMD_INIT || c == BV_CMD_INITPROC || c == BV_CMD_TERM || c == BV_CMD_TERMPROC ||
            c == BV_CMD_QUERYCAPS || c == BV_CMD_QUERYMODES || c == BV_CMD_SETMODE ||
            c == BV_CMD_PALETTE || c == BV_CMD_EVENT)
            continue;
        if (c == 8 || c == 9 || c == 10 || c == 11 || c == 12 || c == 17 || c == 18 || c == 20)
            want = BV_SIMULATE;
        else if (c == BV_CMD_REQUESTHW)
            want = BV_OK;
        else
            want = BV_UNSUPPORTED;
        rc = bv_syscall4((void *)entry, 100, c, 0, 0, esp);
        if (rc != want) { printf("FAIL  command %lu returned %lu, wanted %lu\n", c, rc, want); fails++; }
    }
    printf("INFO  dispatch policy table checked for commands 8-24\n");

    memset(&pp, 0, sizeof pp);
    if (initproc) {
        rc = bv_syscall4((void *)entry, 100, BV_CMD_INITPROC, 0, (BV_U32)&pp, esp);
        printf("INFO  INITPROC rc=%lu vramVirt=%08lX\n", rc, pp.vramVirt);
        CHECK(rc == BV_OK && pp.vramVirt != 0, "INITPROC maps the framebuffer");
        rc = bv_syscall4((void *)entry, 100, BV_CMD_TERMPROC, 0, 0, esp);
        CHECK(rc == BV_OK, "TERMPROC");
    } else {
        printf("INFO  INITPROC skipped (use -p)\n");
    }
    rc = bv_syscall4((void *)entry, 100, BV_CMD_TERM, 0, 0, esp);
    CHECK(rc == BV_OK, "TERM");
    rc = bv_syscall4((void *)entry, 100, BV_CMD_SETMODE, (BV_U32)&id, 0, esp);
    CHECK(rc == BV_ERROR, "after TERM, commands are refused");
}

/* Bad and missing arguments, bad ids, re-INIT, per-process mapping. Needs a good BANANA_FB. */
static void t_robust(const char *name)
{
    HMODULE h = 0;
    char err[128];
    PFN entry = 0;
    BV_U32 esp[2], rc, sel, id, i;
    BV_InitIn in;
    BV_InitOut out;
    BV_InitProcOut pp1, pp2;
    static const BV_U32 oddCmds[] = { 21, 22, 100, 255, 0xFFFFFFFFUL };

    printf("-- robustness: %s.DLL\n", name);
    if (DosLoadModule((PSZ)err, sizeof err, (PSZ)name, &h) ||
        DosQueryProcAddr(h, 0, "HWEntry", &entry)) { CHECK(0, "load"); return; }
    memset(&in, 0, sizeof in); in.length = sizeof in;
    memset(&out, 0, sizeof out);

    rc = bv_syscall4((void *)entry, 100, BV_CMD_INIT, (BV_U32)&in, 0, esp);
    CHECK(rc == BV_ERR_BAD_PARAM, "INIT without an output block -> BAD_PARAM");
    rc = bv_syscall4((void *)entry, 100, BV_CMD_QUERYCAPS, 0, (BV_U32)&out, esp);
    CHECK(rc == BV_ERROR, "any command before INIT -> BV_ERROR");

    rc = bv_syscall4((void *)entry, 100, BV_CMD_INIT, (BV_U32)&in, (BV_U32)&out, esp);
    CHECK(rc == BV_OK && out.classCount == 1, "INIT ok");

    rc = bv_syscall4((void *)entry, 100, BV_CMD_INITPROC, 0, 0, esp);
    CHECK(rc == BV_ERR_BAD_PARAM, "INITPROC without an output block -> BAD_PARAM");
    rc = bv_syscall4((void *)entry, 100, BV_CMD_QUERYCAPS, 0, 0, esp);
    CHECK(rc == BV_ERR_BAD_PARAM, "QUERYCAPS without an output block -> BAD_PARAM");
    rc = bv_syscall4((void *)entry, 100, BV_CMD_QUERYMODES, 1, 0, esp);
    CHECK(rc == BV_ERR_BAD_PARAM, "QUERYMODES without an output block -> BAD_PARAM");
    rc = bv_syscall4((void *)entry, 100, BV_CMD_QUERYMODES, 0, (BV_U32)&out, esp);
    CHECK(rc == BV_ERR_BAD_PARAM, "QUERYMODES without a selector -> BAD_PARAM");
    sel = 3;
    rc = bv_syscall4((void *)entry, 100, BV_CMD_QUERYMODES, (BV_U32)&sel, (BV_U32)&out, esp);
    CHECK(rc == BV_ERR_BAD_PARAM, "QUERYMODES selector 3 -> BAD_PARAM");
    sel = 0;
    rc = bv_syscall4((void *)entry, 100, BV_CMD_QUERYMODES, (BV_U32)&sel, (BV_U32)&out, esp);
    CHECK(rc == BV_ERR_BAD_PARAM, "QUERYMODES selector 0 -> BAD_PARAM");
    rc = bv_syscall4((void *)entry, 100, BV_CMD_SETMODE, 0, 0, esp);
    CHECK(rc == BV_ERR_BAD_PARAM, "SETMODE without an id -> BAD_PARAM");
    rc = bv_syscall4((void *)entry, 100, BV_CMD_PALETTE, 0, 0, esp);
    CHECK(rc == BV_UNSUPPORTED, "PALETTE without a block -> UNSUPPORTED");

    for (i = 0; i < sizeof oddCmds / sizeof oddCmds[0]; i++) {
        rc = bv_syscall4((void *)entry, 100, oddCmds[i], 0, 0, esp);
        if (rc != BV_UNSUPPORTED) { printf("FAIL  command %lu -> %lu\n", oddCmds[i], rc); fails++; }
    }
    printf("INFO  invalid command ids 21, 22, 100, 255, 0xFFFFFFFF checked\n");
    rc = bv_syscall4((void *)entry, 99, BV_CMD_QUERYCAPS, 0, (BV_U32)&out, esp);
    CHECK(rc == BV_ERROR, "gid below the base -> BV_ERROR");
    rc = bv_syscall4((void *)entry, 0xFFFFFFFFUL, BV_CMD_QUERYCAPS, 0, (BV_U32)&out, esp);
    CHECK(rc == BV_ERROR, "gid 0xFFFFFFFF -> BV_ERROR");
    rc = bv_syscall4((void *)entry, 101, BV_CMD_QUERYCAPS, 0, (BV_U32)&out, esp);
    CHECK(rc == BV_ERROR, "gid above the last class -> BV_ERROR");

    /* a second INIT starts over */
    rc = bv_syscall4((void *)entry, 200, BV_CMD_INIT, (BV_U32)&in, (BV_U32)&out, esp);
    CHECK(rc == BV_OK && out.classCount == 1, "second INIT (new base gid 200) ok");
    rc = bv_syscall4((void *)entry, 100, BV_CMD_QUERYCAPS, 0, (BV_U32)&out, esp);
    CHECK(rc == BV_ERROR, "old base gid is refused after re-INIT");
    id = 1;
    rc = bv_syscall4((void *)entry, 200, BV_CMD_SETMODE, (BV_U32)&id, 0, esp);
    CHECK(rc == BV_OK, "SETMODE works after re-INIT");

    /* per-process mapping: same pointer for the same process, works again after TERMPROC */
    memset(&pp1, 0, sizeof pp1); memset(&pp2, 0, sizeof pp2);
    rc = bv_syscall4((void *)entry, 200, BV_CMD_INITPROC, 0, (BV_U32)&pp1, esp);
    CHECK(rc == BV_OK && pp1.vramVirt != 0 && pp1.length == 8, "INITPROC maps the framebuffer");
    rc = bv_syscall4((void *)entry, 200, BV_CMD_INITPROC, 0, (BV_U32)&pp2, esp);
    CHECK(rc == BV_OK && pp2.vramVirt == pp1.vramVirt, "INITPROC again, same process: same pointer, no second mapping");
    rc = bv_syscall4((void *)entry, 200, BV_CMD_TERMPROC, 0, 0, esp);
    CHECK(rc == BV_OK, "TERMPROC");
    rc = bv_syscall4((void *)entry, 200, BV_CMD_TERMPROC, 0, 0, esp);
    CHECK(rc == BV_OK, "TERMPROC twice is harmless");
    rc = bv_syscall4((void *)entry, 200, BV_CMD_INITPROC, 0, (BV_U32)&pp2, esp);
    CHECK(rc == BV_OK && pp2.vramVirt != 0, "INITPROC after TERMPROC maps again");
    bv_syscall4((void *)entry, 200, BV_CMD_TERMPROC, 0, 0, esp);
    rc = bv_syscall4((void *)entry, 200, BV_CMD_TERM, 0, 0, esp);
    CHECK(rc == BV_OK, "TERM");
}

/* The start-up note (SET BANANA_LOG=file): lines written by the DLL during the tests above. */
static void t_note(void)
{
    const char *path = getenv("BANANA_LOG");
    static char text[4096];
    FILE *f;
    size_t n;

    printf("-- start-up note file\n");
    if (!path) { printf("INFO  BANANA_LOG not set, skipped\n"); return; }
    f = fopen(path, "rb");
    CHECK(f != 0, "note file exists");
    if (!f) return;
    n = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    text[n] = 0;
    printf("INFO  note file (%u bytes):\n%s", (unsigned)n, text);
    CHECK(strstr(text, "ok, classes=1") != 0, "note: INIT ok");
    CHECK(strstr(text, "lock code=") != 0, "note: code and data lock results");
    CHECK(strstr(text, "SETMODE id=00000001 rc=00000000") != 0, "note: SETMODE");
    CHECK(strstr(text, "INITPROC pid=") != 0, "note: INITPROC mapping");
}

/* The Gen9 decode, fed with the values read from the target machine. */
static void t_gen9(void)
{
    static const BV_Gen9Regs good = { 0x077F04AFUL, 0x84000000UL, 0x78UL, 0x04AF077FUL, 0UL, 0UL };
    static const struct { int field; BV_U32 value; int want; } c[] = {
        { 1, 0x04000000UL, BV_G9E_DISABLED },      /* plane off */
        { 1, 0x84000400UL, BV_G9E_TILED },         /* X tiled */
        { 1, 0x8E000000UL, BV_G9E_FORMAT },        /* RGB565 */
        { 1, 0x84000002UL, BV_G9E_ROTATED },       /* 180 degrees */
        { 5, 0x00000010UL, BV_G9E_ROTATED },       /* plane offset */
        { 0, 0x063F04AFUL, BV_G9E_SIZE },          /* pipe 1600 wide, plane 1920 */
        { 2, 0x77UL,       BV_G9E_STRIDE },        /* shorter than a line */
        { 4, 0x10000000UL, BV_G9E_APERTURE }       /* surface beyond 256 MB */
    };
    BV_ModeInfo m, ref;
    BV_Gen9Regs r;
    unsigned i;
    int rc, bad = 0;

    printf("-- Gen9 framebuffer detection (decode only, no hardware)\n");
    memset(&m, 0, sizeof m); memset(&ref, 0, sizeof ref);
    rc = bv_gen9_decode(&good, 0xA000000CUL, 0, &m);
    bv_fb_parse("0xA0000000,1920,1200,32,7680,BGR4", &ref);
    CHECK(rc == BV_G9E_OK && memcmp(&m, &ref, sizeof m) == 0,
          "target registers give exactly the setting that ran on that machine");
    for (i = 0; i < sizeof c / sizeof c[0]; i++) {
        r = good;
        ((BV_U32 *)&r)[c[i].field] = c[i].value;
        memset(&m, 0x5A, sizeof m);
        rc = bv_gen9_decode(&r, 0xA000000CUL, 0, &m);
        if (rc != c[i].want || m.length != 0x5A5A5A5AUL) {
            printf("FAIL  gen9 case %u: got %d, wanted %d\n", i, rc, c[i].want); fails++; bad++;
        }
    }
    printf("INFO  %u rejection cases run, %d wrong\n", i, bad);
    CHECK(bv_gen9_decode(&good, 0xA000000CUL, 1, &m) == BV_G9E_APERTURE, "aperture above 4 GB refused");
    CHECK(bv_gen9_decode(&good, 0x0000E001UL, 0, &m) == BV_G9E_APERTURE, "I/O BAR refused");
    r = good; r.planeCtl |= 0x00100000UL;
    CHECK(bv_gen9_decode(&r, 0xA000000CUL, 0, &m) == BV_G9E_OK && m.pixelFormat == BV_PF_RGB4,
          "swapped colour order is reported as RGB4");
}

/* The copy step of the shadow framebuffer, on ordinary memory. */
static void t_sync(void)
{
    static BV_U32 sh[4 * 16], ref[4 * 16], scr[4 * 16];
    BV_U32 i, n;

    printf("-- shadow copy step (no hardware)\n");
    for (i = 0; i < 64; i++) { sh[i] = i; ref[i] = 0xAAAAAAAAUL; scr[i] = 0x55555555UL; }
    n = bv_shadow_sync(sh, ref, scr, 16, 4, 1);
    CHECK(n == 256 && !memcmp(sh, scr, sizeof sh) && !memcmp(sh, ref, sizeof sh), "full pass sends everything");
    CHECK(bv_shadow_sync(sh, ref, scr, 16, 4, 0) == 0, "nothing changed: nothing sent");
    sh[16 + 3] = 1000; sh[16 + 9] = 2000; sh[48 + 15] = 3000;
    scr[0] = 777;               /* something drawn straight to the screen, in an unchanged line */
    n = bv_shadow_sync(sh, ref, scr, 16, 4, 0);
    CHECK(n == 7 * 4 + 4, "only the changed spans are sent");
    CHECK(scr[19] == 1000 && scr[25] == 2000 && scr[63] == 3000, "changed pixels arrive");
    CHECK(scr[0] == 777, "unchanged parts of the screen are left alone");
    sh[5] = BV_SHADOW_FOREIGN;
    scr[5] = 888;
    bv_shadow_sync(sh, ref, scr, 16, 4, 0);
    CHECK(scr[5] == 888, "the foreign mark is never sent to the screen");
    sh[5] = 5;
    bv_shadow_sync(sh, ref, scr, 16, 4, 0);
    CHECK(scr[5] == 5, "the old pixel drawn again over a foreign mark is sent");
}

/* The whole path, in a VM: INITPROC hands out the shadow and the thread copies it to the screen.
   Needs BANANA_FB and BANANA_SHADOW. Changes 64 pixels at the top left for a moment. */
static void t_shadow(const char *name)
{
    HMODULE h;
    PFN entry;
    char err[100];
    BV_InitIn in;
    BV_InitOut out;
    BV_InitProcOut proc;
    BV_U32 id = 1, esp[2], i, saved[64];
    BV_U32 *sh, *real;
    BV_U8 *r3 = 0, *r0 = 0;
    int ok;

    printf("-- shadow framebuffer through %s.DLL\n", name);
    if (DosLoadModule((PSZ)err, sizeof err, (PSZ)name, &h) ||
        DosQueryProcAddr(h, 0, "HWEntry", &entry)) { CHECK(0, "load"); return; }
    memset(&in, 0, sizeof in); in.length = sizeof in;
    memset(&out, 0, sizeof out);
    memset(&proc, 0, sizeof proc);
    CHECK(bv_syscall4((void *)entry, 100, BV_CMD_INIT, (BV_U32)&in, (BV_U32)&out, esp) == BV_OK, "INIT");
    CHECK(bv_syscall4((void *)entry, 100, BV_CMD_SETMODE, (BV_U32)&id, 0, esp) == BV_OK, "SETMODE");
    CHECK(bv_syscall4((void *)entry, 100, BV_CMD_INITPROC, 0, (BV_U32)&proc, esp) == BV_OK, "INITPROC");
    if (!bv_vman_load() || bv_VHMapVRAM(0xE0000000UL, 0x10000UL, &r3, &r0) || !r3) { CHECK(0, "map"); return; }
    sh = (BV_U32 *)proc.vramVirt;
    real = (BV_U32 *)r3;
    printf("INFO  handed out %08lX, framebuffer mapped at %08lX\n", proc.vramVirt, (BV_U32)real);
    CHECK(sh != 0 && sh != real, "the address handed out is not the framebuffer");
    if (!sh || sh == real) return;
    DosSleep(300);
    for (i = 0; i < 64; i++) saved[i] = sh[i];
    for (i = 0; i < 64; i++) sh[i] = 0x00FF8000UL + i;
    DosSleep(300);
    ok = 1;
    for (i = 0; i < 64; i++) if (real[i] != 0x00FF8000UL + i) ok = 0;
    CHECK(ok, "what is drawn into the shadow arrives on the screen");
    for (i = 0; i < 64; i++) sh[i] = saved[i];
    DosSleep(300);
    ok = 1;
    for (i = 0; i < 64; i++) if (real[i] != saved[i]) ok = 0;
    CHECK(ok, "and the original pixels are put back");

    {   /* direct drawing, as DIVE does it: announce, write the screen, release */
        static BV_U32 rect[4], req[4];
        rect[0] = 0; rect[1] = 1; rect[2] = 64; rect[3] = 0;       /* x 0..64, row 0 */
        req[0] = sizeof req; req[1] = 1; req[2] = 1; req[3] = (BV_U32)rect;
        bv_syscall4((void *)entry, 100, BV_CMD_REQUESTHW, (BV_U32)req, 0, esp);
        for (i = 0; i < 64; i++) real[i] = 0x000080FFUL + i;
        req[1] = 0; req[2] = 0;
        bv_syscall4((void *)entry, 100, BV_CMD_REQUESTHW, (BV_U32)req, 0, esp);
        ok = 1;
        for (i = 0; i < 64; i++) if (sh[i] != BV_SHADOW_FOREIGN) ok = 0;
        CHECK(ok, "the area drawn directly is marked foreign in the shadow");
        DosSleep(300);
        ok = 1;
        for (i = 0; i < 64; i++) if (real[i] != 0x000080FFUL + i) ok = 0;
        CHECK(ok, "and stays on the screen");
        for (i = 0; i < 64; i++) sh[i] = saved[i];
        DosSleep(300);
        ok = 1;
        for (i = 0; i < 64; i++) if (real[i] != saved[i]) ok = 0;
        CHECK(ok, "later desktop drawing of the old pixels replaces it");
    }
}

/* Pointer pictures: the layout recorded on the target, rendered for the cursor plane. */
static void t_shape(void)
{
    static BV_U8 andm[128], xorm[128];
    static BV_U32 color[32 * 32], out[64 * 64];
    static BV_Shape s;
    static BV_U32 in[9];

    printf("-- pointer pictures (no hardware)\n");
    memset(andm, 0xFF, sizeof andm);
    memset(xorm, 0, sizeof xorm);
    andm[0] = 0x3F;                 /* row 0: pixel 0 opaque white, pixel 1 opaque black */
    xorm[0] = 0x80;
    andm[40] = 0xFF; xorm[40] = 0x80;        /* row 10, pixel 0: inverting */
    andm[124] = 0x7F;                        /* row 31, pixel 0: black (row order) */
    in[0] = sizeof in; in[1] = (BV_U32)andm; in[2] = (BV_U32)xorm; in[3] = 0;
    in[4] = 1; in[5] = 32; in[6] = 32; in[7] = 3; in[8] = 4;
    CHECK(bv_shape_take(&s, in) && s.width == 32 && s.stride == 4 && s.hotX == 3 && s.hotY == 4,
          "picture and hot spot taken");
    bv_shape_render(&s, out);
    CHECK(out[0] == 0xFFFFFFFFUL && out[1] == 0xFF000000UL && out[2] == 0, "white, black, transparent");
    CHECK(out[31 * 64] == 0xFF000000UL, "rows run top to bottom");
    CHECK(out[10 * 64] == 0xFF000000UL && out[10 * 64 + 1] == 0xFFFFFFFFUL && out[9 * 64] == 0xFFFFFFFFUL,
          "an inverting pixel is black with a white edge");
    CHECK(out[40] == 0 && out[40 * 64] == 0, "outside the picture is transparent");
    color[1] = 0x00123456UL; color[5] = 0x00ABCDEFUL;
    in[3] = (BV_U32)color; in[4] = 32;
    CHECK(bv_shape_take(&s, in) && s.hasColor, "colour picture taken");
    bv_shape_render(&s, out);
    CHECK(out[1] == 0xFF123456UL && out[5] == 0xFFABCDEFUL && out[2] == 0, "colour pixels, transparency from the mask");
    in[5] = 300;
    CHECK(!bv_shape_take(&s, in), "an impossible size is refused");
}

/* the turned copy step: where pixels land, what is sent, and the foreign mark */
static void test_turn(void)
{
    enum { W = 40, H = 50, PITCH = 56 };            /* picture W x H; screen H x W, padded lines */
    static BV_U32 sh[W * H], ref[W * H], scr[PITCH * W];
    BV_U32 x, y, rot, bad, sent;

    for (rot = 90; rot <= 270; rot += 180) {
        for (y = 0; y < H; y++)
            for (x = 0; x < W; x++) sh[y * W + x] = (y << 8) | x;
        for (x = 0; x < PITCH * W; x++) scr[x] = 0x111111UL;
        bv_shadow_sync_turned(sh, ref, scr, W, H, PITCH, rot, 1);
        for (bad = 0, y = 0; y < H; y++)
            for (x = 0; x < W; x++)
                if (scr[rot == 90 ? (W - 1 - x) * PITCH + y : x * PITCH + (H - 1 - y)] != ((y << 8) | x)) bad++;
        printf("%s  turn %lu: every pixel in place (%lu wrong)\n", bad ? "FAIL" : "PASS", rot, bad);
        if (bad) fails++;
        for (bad = 0, y = 0; y < W; y++)
            for (x = H; x < PITCH; x++) if (scr[y * PITCH + x] != 0x111111UL) bad++;
        sent = bv_shadow_sync_turned(sh, ref, scr, W, H, PITCH, rot, 0);
        printf("%s  turn %lu: nothing past the lines, nothing sent when unchanged\n",
               bad || sent ? "FAIL" : "PASS", rot);
        if (bad || sent) fails++;
        sh[49 * W + 7] = 0xABCDEFUL;                 /* last band is short */
        sh[3 * W + 5] = BV_SHADOW_FOREIGN;
        scr[rot == 90 ? (W - 1 - 5) * PITCH + 3 : 5 * PITCH + (H - 1 - 3)] = 0x222222UL;
        sent = bv_shadow_sync_turned(sh, ref, scr, W, H, PITCH, rot, 0);
        bad = scr[rot == 90 ? (W - 1 - 7) * PITCH + 49 : 7 * PITCH + 0] != 0xABCDEFUL;
        bad |= scr[rot == 90 ? (W - 1 - 5) * PITCH + 3 : 5 * PITCH + (H - 1 - 3)] != 0x222222UL;
        printf("%s  turn %lu: a change arrives, a foreign pixel is left alone (%lu bytes)\n",
               bad || !sent ? "FAIL" : "PASS", rot, sent);
        if (bad || !sent) fails++;
    }
}

/* the scaled mode: which sizes are taken, where the picture goes, the start phase */
static void test_fit(void)
{
    static const struct { const char *s; int ok; } sizes[] = {
        { "1280x800", 1 }, { "1680x1050", 1 }, { "1024x768", 1 }, { "1920x1080", 1 },
        { "1920x1200", 0 }, { "1366x768", 0 }, { "2560x1440", 0 }, { "640x400", 0 },
        { "1280", 0 }, { "1280x800x32", 0 }, { "", 0 } };
    BV_U32 i, w, h, x, y, ww, wh, bad = 0;

    for (i = 0; i < sizeof sizes / sizeof sizes[0]; i++)
        if (bv_fit_parse(sizes[i].s, 1920, 1200, &w, &h) != sizes[i].ok) { printf("      size '%s'\n", sizes[i].s); bad++; }
    printf("%s  scale: sizes accepted and refused\n", bad ? "FAIL" : "PASS");
    if (bad) fails++;
    bv_fit_window(1280, 800, 1920, 1200, &x, &y, &ww, &wh);
    bad = x != 0 || y != 0 || ww != 1920 || wh != 1200;
    bv_fit_window(1920, 1080, 1920, 1200, &x, &y, &ww, &wh);
    bad |= x != 0 || y != 60 || ww != 1920 || wh != 1080;
    bv_fit_window(1024, 768, 1920, 1200, &x, &y, &ww, &wh);
    bad |= x != 160 || y != 0 || ww != 1600 || wh != 1200;
    printf("%s  scale: fills the panel, or bars with the picture centred\n", bad ? "FAIL" : "PASS");
    if (bad) fails++;
    {
        BV_U32 lw[8], lh[8], n = bv_fit_list(1920, 1200, lw, lh, 8);
        bad = n != 6 || lw[0] != 1920 || lh[0] != 1200 || lw[1] != 1920 || lh[1] != 1080 || lw[5] != 1024;
        bad |= bv_fit_list(1920, 1200, lw, lh, 1) != 1 || lw[0] != 1920;
        bad |= bv_fit_list(1280, 800, lw, lh, 8) != 2 || lw[1] != 1024 || lh[1] != 768;
        printf("%s  scale: list of sizes (%lu on a 1920x1200 panel)\n", bad ? "FAIL" : "PASS", n);
        if (bad) fails++;
    }
    /* 2:3 starts at -1/6 (0xD555 -> 0x3554); 1:1 at 0 with the trip bit */
    bad = bv_fit_phase(1280, 1920) != 0x3554UL || bv_fit_phase(1200, 1200) != 0x0001UL;
    printf("%s  scale: start phase\n", bad ? "FAIL" : "PASS");
    if (bad) fails++;
}

int main(int argc, char **argv)
{
    int i, p = 0;
    const char *what = argc > 1 ? argv[1] : "all";

    for (i = 1; i < argc; i++) if (!strcmp(argv[i], "-p")) p = 1;
    if (!strcmp(what, "wrap") || !strcmp(what, "all")) t_wrap();
    if (!strcmp(what, "pci") || !strcmp(what, "all")) t_pci();
    if (!strcmp(what, "conf") || !strcmp(what, "all")) t_conf();
    if (!strcmp(what, "initfail")) t_initfail(argc > 2 ? argv[2] : "BANANAGD");
    if (!strcmp(what, "dll")) { t_dll(argc > 2 ? argv[2] : "BANANAGD", p); if (p) t_note(); }
    if (!strcmp(what, "robust")) t_robust(argc > 2 ? argv[2] : "BANANAGD");
    if (!strcmp(what, "gen9") || !strcmp(what, "all")) t_gen9();
    if (!strcmp(what, "sync") || !strcmp(what, "all")) t_sync();
    if (!strcmp(what, "shape") || !strcmp(what, "all")) t_shape();
    if (!strcmp(what, "turn") || !strcmp(what, "all")) test_turn();
    if (!strcmp(what, "fit") || !strcmp(what, "all")) test_fit();
    if (!strcmp(what, "shadow")) t_shadow(argc > 2 ? argv[2] : "BANANAGD");
    if (!strcmp(what, "all")) t_dll("BANANAGD", 0);
    printf("== %d failure(s)\n", fails);
    return fails;
}
