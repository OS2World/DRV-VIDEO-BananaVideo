/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, OpenGRADD contributors */
/* Copyright (c) 2026, Banana Video contributors */
/*
 * The core's needs from the process model, all ring 3:
 *  - bv_core_pid(): the id of the calling process (INITPROC and TERMPROC);
 *  - bv_trace_start(): optional post-mortem trace. If the environment variable BANANA_TRACE
 *    names a file, a helper thread rewrites that file (write-through) every ~100 ms while the
 *    call trace kept by the core (bv_trace, filled at ring 0 with plain stores) changes. After a
 *    hang the file shows the last commands and whether the last one returned.
 * Kept apart from the logging code so a GRADD that does not log carries no log buffers (they
 * would be pinned with the rest of the data, SPEC 10.1).
 */
#define INCL_DOSPROCESS
#define INCL_DOSFILEMGR
#define INCL_DOSMISC
#define INCL_DOSERRORS
#include <os2.h>
#include "bv.h"

BV_Trace bv_trace;

BV_U32 bv_core_pid(void)
{
    PTIB t;
    PPIB p;

    if (DosGetInfoBlocks(&t, &p) != 0) return 0;
    return p->pib_ulpid;
}

static BV_U32 lastWrite, lastN;
static char traceName[260];

static int put_hex(char *b, int pos, BV_U32 v)
{
    int i;
    for (i = 7; i >= 0; i--) b[pos++] = "0123456789ABCDEF"[(v >> (i * 4)) & 15];
    return pos;
}

static int put_str(char *b, int pos, const char *s)
{
    while (*s) b[pos++] = *s++;
    return pos;
}

static void trace_write(void)
{
    char buf[1400];
    int pos = 0, i;
    HFILE h;
    ULONG act, wr;
    BV_U32 n = bv_trace.n, first, k;

    pos = put_str(buf, pos, "calls=");
    pos = put_hex(buf, pos, n);
    pos = put_str(buf, pos, "\r\ncount per command 0..21:\r\n");
    for (i = 0; i < 22; i++) {
        pos = put_hex(buf, pos, bv_trace.cnt[i]);
        buf[pos++] = (i % 6 == 5) ? '\n' : ' ';
    }
    pos = put_str(buf, pos, "\r\nlast calls, oldest first: seq cmd rc (FFFFFFFF = had not returned)\r\n");
    first = n > 32 ? n - 32 : 0;
    for (k = first; k < n; k++) {
        BV_U32 e = bv_trace.ent[k & 31];
        pos = put_hex(buf, pos, e >> 8);
        buf[pos++] = ' ';
        pos = put_hex(buf, pos, e & 0xFF);
        buf[pos++] = ' ';
        pos = put_hex(buf, pos, bv_trace.rc[k & 31]);
        buf[pos++] = '\r'; buf[pos++] = '\n';
    }
    if (DosOpen(traceName, &h, &act, 0, 0, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                OPEN_SHARE_DENYNONE | OPEN_ACCESS_WRITEONLY | OPEN_FLAGS_WRITE_THROUGH | OPEN_FLAGS_FAIL_ON_ERROR, 0) != 0)
        return;
    DosWrite(h, buf, (ULONG)pos, &wr);
    DosClose(h);
}

static void APIENTRY trace_thread(ULONG arg)
{
    ULONG now;

    (void)arg;
    for (;;) {
        DosSleep(50);
        if (DosQuerySysInfo(QSV_MS_COUNT, QSV_MS_COUNT, &now, sizeof now) != 0) continue;
        if (bv_trace.n == lastN || now - lastWrite < 100) continue;
        lastWrite = now;
        lastN = bv_trace.n;
        trace_write();
    }
}

/* Called once per process after its framebuffer mapping succeeded. */
void bv_trace_start(void)
{
    PSZ name = 0;
    TID tid;
    int i;

    if (DosScanEnv("BANANA_TRACE", &name) != 0 || !name || !*name) return;
    for (i = 0; name[i] && i < 259; i++) traceName[i] = name[i];
    traceName[i] = 0;
    DosCreateThread(&tid, trace_thread, 0, 0, 16384);
}
