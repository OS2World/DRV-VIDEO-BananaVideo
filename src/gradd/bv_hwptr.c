/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
/*
 * The hardware pointer thread (see bv_hwptr.h). Ring 3 only.
 * Register offsets, bit fields and write order follow the MIT i915 files intel_cursor.c,
 * intel_cursor_regs.h and skl_universal_plane_regs.h (see NOTICE).
 */
#define INCL_DOSPROCESS
#define INCL_DOSMODULEMGR
#define INCL_DOSMISC
#include <os2.h>
#include "bv.h"
#include "bv_shadow.h"
#include "bv_hwptr.h"
#include "bv_shape.h"
#include "bv_bright.h"
#include "bv_scale.h"

#define PLANE_CTL      0x70180
#define PLANE_SIZE     0x70190
#define PLANE_SURF     0x7019C
#define PLANE_BUF_CFG  0x7027C
#define CURCNTR        0x70080
#define CURBASE        0x70084
#define CURPOS         0x70088
#define CUR_FBC_CTL    0x700A0
#define CUR_WM0        0x70140
#define CUR_BUF_CFG    0x7017C

#define IMAGE_SIDE     BV_SHAPE_SIDE
#define IMAGE_BYTES    (IMAGE_SIDE * IMAGE_SIDE * 4)
#define DDB_START      448            /* buffer blocks for the cursor: 448..479 */
#define DDB_END        479
#define CUR_ON         0x27           /* 64x64 ARGB */
#define CUR_TURNED     0x8000         /* the picture half a turn (MCURSOR_ROTATE_180) */
#define PLANE_TURNED   2              /* PLANE_CTL bits 1:0 */
#define WM0_VALUE      0x80004008UL   /* enabled, 1 line, 8 blocks */

#define START_DELAY_MS 8000           /* let Presentation Manager come up first */
#define PMWIN_WINQUERYPOINTERPOS 823  /* export numbers; PMWIN is not linked to the driver */
#define PMWIN_WINQUERYSYSVALUE   829
#define SYSVALUE_POINTERLEVEL    44   /* not 0 while a program has hidden the pointer */

#define REG(r) h.mmio[(r) / 4]

typedef BOOL (APIENTRY *QueryPos)(HWND, PPOINTL);
typedef LONG (APIENTRY *QueryValue)(HWND, LONG);

static volatile BV_U32 hidden, events, lastEvent, reshape;
static BV_Shape shape;                  /* the latest picture from SETPTR */
static volatile BV_U32 shapeSerial;     /* odd while it is being written */
static BV_U32 rendered[IMAGE_SIDE * IMAGE_SIDE];

static struct {
    volatile BV_U32 *mmio;
    volatile BV_U32 *image;
    BV_U32 width, height, turn;
    BV_U32 flipped;              /* the chip shows plane and cursor half a turn */
} h;

#define CURSOR_ON (h.flipped ? CUR_ON | CUR_TURNED : CUR_ON)

/* position of the cursor picture's top left corner on the screen as it is read out */
static BV_U32 screen_pos(long x, long y);

/* the arrow, tip at the top left: X = black outline, o = white, . = transparent */
static const char *const arrow[] = {
    "X...........", "XX..........", "XoX.........", "XooX........", "XoooX.......",
    "XooooX......", "XoooooX.....", "XooooooX....", "XoooooooX...", "XooooooooX..",
    "XoooooooooX.", "XooooooXXXXX", "XoooXooX....", "XooXXooX....", "XoX..XooX...",
    "XX...XooX...", "X.....XooX..", "......XooX..", ".......XX..."
};

/* copy a picture into image memory, turned like the screen */
static void put_image(volatile BV_U32 *to, const BV_U32 *from)
{
    int u, v, n = IMAGE_SIDE - 1;

    for (v = 0; v < IMAGE_SIDE; v++)
        for (u = 0; u < IMAGE_SIDE; u++) {
            int x = h.turn == 90 ? v : h.turn == 270 ? n - v : u;
            int y = h.turn == 90 ? n - u : h.turn == 270 ? u : v;
            to[y * IMAGE_SIDE + x] = from[v * IMAGE_SIDE + u];
        }
}

static void draw_arrow(void)
{
    int x, y, rows = sizeof arrow / sizeof arrow[0];

    for (y = 0; y < IMAGE_SIDE; y++)
        for (x = 0; x < IMAGE_SIDE; x++) {
            char c = (y / 2 < rows && x / 2 < 12) ? arrow[y / 2][x / 2] : '.';   /* drawn twice as big */
            rendered[y * IMAGE_SIDE + x] = (c == 'X') ? 0xFF000000UL : (c == 'o') ? 0xFFFFFFFFUL : 0;
        }
    put_image(h.image, rendered);
}

static BV_U32 cursor_pos(long x, long y)
{
    BV_U32 px = x < 0 ? 0x8000UL | (BV_U32)-x : (BV_U32)x;
    BV_U32 py = y < 0 ? 0x8000UL | (BV_U32)-y : (BV_U32)y;
    return (py << 16) | px;
}

static BV_U32 screen_pos(long x, long y)
{
    if (h.flipped) {             /* the same square, half a turn round the screen's middle */
        x = (long)h.width - IMAGE_SIDE - x;
        y = (long)h.height - IMAGE_SIDE - y;
    }
    return cursor_pos(x, y);
}

static void enable(BV_U32 pos, BV_U32 base)
{
    REG(CUR_WM0) = WM0_VALUE;
    REG(CUR_BUF_CFG) = ((BV_U32)DDB_END << 16) | DDB_START;
    REG(CUR_FBC_CTL) = 0;
    REG(CURCNTR) = CURSOR_ON;
    REG(CURPOS) = pos;
    REG(CURBASE) = base;
}

void bv_hwptr_shape(const void *pin)
{
    shapeSerial |= 1;
    if (bv_shape_take(&shape, pin)) shapeSerial++;       /* even: complete */
    else shapeSerial--;
}

/* put the latest picture into image slot n; returns 0 if it changed while being read */
static int load_shape(BV_U32 n, long *hotX, long *hotY)
{
    BV_U32 serial = shapeSerial;
    volatile BV_U32 *to = h.image + n * (IMAGE_BYTES / 4);

    if (serial & 1) return 0;
    bv_shape_render(&shape, rendered);
    *hotX = shape.hotX;
    *hotY = shape.hotY;
    if (shapeSerial != serial) return 0;
    put_image(to, rendered);
    return 1;
}

void bv_hwptr_event(BV_U32 event)
{
    lastEvent = event;
    events++;
    if (event == BV_EVENT_BACKGROUND) hidden = 1;
    else if (event == BV_EVENT_FOREGROUND) hidden = 0;
}

static void APIENTRY pointer_thread(ULONG arg)
{
    HMODULE pm = 0;
    PFN fn = 0;
    char err[64];
    QueryPos query;
    QueryValue value = 0;
    LONG level, lastLevel = 0;
    BV_U32 levelNotes = 0;
    POINTL pt;
    BV_U32 v, ctl, pos, last, moves = 0, loops = 0, seen = 0, notes = 0;
    LONG x, y;
    BV_U32 timer = 0;
    long hotX = 0, hotY = 0, newX, newY;
    BV_U32 slot = 0, base = BV_CUR_IMAGE_OFFSET, loaded = 0, changed;

    (void)arg;
    DosSleep(START_DELAY_MS);
    bv_bright_start(h.mmio);
    if (DosLoadModule((PSZ)err, sizeof err, (PSZ)"PMWIN", &pm) != 0 ||
        DosQueryProcAddr(pm, PMWIN_WINQUERYPOINTERPOS, 0, &fn) != 0) {
        bv_note3("hwptr: no position function", 0, 0, 0);
        return;
    }
    query = (QueryPos)fn;
    if (DosQueryProcAddr(pm, PMWIN_WINQUERYSYSVALUE, 0, &fn) == 0) value = (QueryValue)fn;

    /* refuse to write unless the chip is in the state that was examined */
    v = REG(PLANE_SIZE);
    ctl = REG(PLANE_CTL);
    if (v != (((h.height - 1) << 16) | (h.width - 1)) || !(ctl & 0x80000000UL) ||
        (REG(PLANE_BUF_CFG) >> 16) >= DDB_START) {
        bv_note3("hwptr: unexpected registers: size ctl buf", v, ctl, REG(PLANE_BUF_CFG));
        return;
    }
    draw_arrow();
    if (h.image[h.turn == 90 ? (IMAGE_SIDE - 1) * IMAGE_SIDE : h.turn == 270 ? IMAGE_SIDE - 1 : 0] != 0xFF000000UL) {
        bv_note3("hwptr: the image did not arrive", h.image[0], 0, 0);
        return;
    }
    last = ((h.height / 2) << 16) | (h.width / 2);
    enable(last, base);
    bv_note3("hwptr on: cntl, image offset", REG(CURCNTR), BV_CUR_IMAGE_OFFSET, 0);

    DosSetPriority(PRTYS_THREAD, PRTYC_FOREGROUNDSERVER, 0, 0);
    for (;;) {
        if (events != seen && notes < 30) {
            seen = events;
            notes++;
            bv_note3("hwptr: event count, last, hidden", seen, lastEvent, hidden);
        }
        if (reshape) {                   /* the screen was turned: the pointer picture too */
            reshape = 0;
            if (shapeSerial) loaded = 0;
            else draw_arrow();
        }
        bv_scale_show(!hidden);          /* full-screen sessions need the firmware's setting */
        level = value ? value((HWND)1 /* HWND_DESKTOP */, SYSVALUE_POINTERLEVEL) : 0;
        if (level != lastLevel && levelNotes < 20) {
            levelNotes++;
            bv_note3("hwptr: pointer level", (BV_U32)level, 0, 0);
        }
        lastLevel = level;
        if (hidden || level > 0) {     /* desktop in the background, or hidden by a program */
            if (REG(CURCNTR) != 0) {
                REG(CURCNTR) = 0;
                REG(CURBASE) = 0;
            }
        } else if (query((HWND)1 /* HWND_DESKTOP */, &pt)) {
            x = pt.x;
            y = (LONG)(h.turn ? h.width : h.height) - 1 - pt.y;     /* PM counts from the bottom */
            changed = 0;
            if (shapeSerial != loaded) {               /* a new picture: into the other slot */
                v = shapeSerial;
                if (load_shape(slot ^ 1, &newX, &newY)) {
                    slot ^= 1;
                    base = BV_CUR_IMAGE_OFFSET + slot * IMAGE_BYTES;
                    hotX = newX;
                    hotY = newY;
                    loaded = v;
                    changed = 1;
                }
            }
            if (h.turn == 90)                          /* picture position to screen position */
                pos = screen_pos(y - hotY, (long)h.height - 1 - x - (IMAGE_SIDE - 1 - hotX));
            else if (h.turn == 270)
                pos = screen_pos((long)h.width - 1 - y - (IMAGE_SIDE - 1 - hotY), x - hotX);
            else
                pos = screen_pos(x - hotX, y - hotY);
            if (REG(CURCNTR) != CURSOR_ON) {              /* switched off behind our back */
                enable(pos, base);
                last = pos;
            } else if (pos != last || changed) {
                REG(CURPOS) = pos;
                REG(CURBASE) = base;                    /* arms position and picture */
                last = pos;
                moves++;
            }
        }
        if (++loops == 4000) bv_note3("hwptr: loops moves position", loops, moves, last);
        if (!(loops & 3)) {                            /* brightness and screen off */
            if (!query((HWND)1 /* HWND_DESKTOP */, &pt)) pt.x = pt.y = 0;
            bv_bright_poll(events, ((BV_U32)pt.y << 16) | ((BV_U32)pt.x & 0xFFFF));
            if (bv_bright_flip(h.flipped)) {                    /* half a turn, done by the chip */
                h.flipped = !h.flipped;
                REG(PLANE_CTL) = (REG(PLANE_CTL) & ~3UL) | (h.flipped ? PLANE_TURNED : 0);
                REG(PLANE_SURF) = REG(PLANE_SURF);     /* makes it take effect */
                bv_note3("hwptr: half turn, flipped, plane control", h.flipped, REG(PLANE_CTL), 0);
            }
            bv_bright_setflipped(h.flipped);
        }
        bv_wait_ms(&timer, 8);
    }
}

void bv_hwptr_turn(BV_U32 rotation, BV_U32 width, BV_U32 height)
{
    if (!width) return;
    h.width = width;
    h.height = height;
    h.turn = rotation;
    reshape = 1;
}

void bv_hwptr_size(BV_U32 width, BV_U32 height)
{
    if (h.turn || !width) return;
    h.width = width;
    h.height = height;
}

void bv_hwptr_start(volatile BV_U32 *mmio, BV_U8 *aperture, BV_U32 width, BV_U32 height,
                    BV_U32 rotation)
{
    TID tid;

    h.mmio = mmio;
    h.image = (volatile BV_U32 *)(aperture + BV_CUR_IMAGE_OFFSET);
    h.width = width;
    h.height = height;
    h.turn = rotation;
    if (DosCreateThread(&tid, pointer_thread, 0, 0, 32768) != 0)
        bv_note3("hwptr: no thread", 0, 0, 0);
}
