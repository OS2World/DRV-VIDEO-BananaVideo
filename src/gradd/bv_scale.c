/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, Banana Video contributors */
/*
 * The picture size (see bv_scale.h). Ring 3 only. Register offsets, bits and write order follow
 * the MIT i915 files intel_display_regs.h, skl_universal_plane_regs.h and skl_scaler.c.
 */
#define INCL_DOSMISC
#include <os2.h>
#include "bv.h"
#include "bv_shadow.h"
#include "bv_scale.h"

#define HTOTAL_EDP    0x6F000      /* low 13 bits: active pixels - 1 */
#define VTOTAL_EDP    0x6F00C
#define DDI_FUNC_EDP  0x6F400      /* bit 31 enabled, bits 14:12 input (0 = pipe A) */
#define TRANSCONF_EDP 0x7F008      /* bit 31 enabled */
#define PIPESRC       0x6001C
#define PLANE_STRIDE  0x70188      /* 64-byte units for a linear surface */
#define PLANE_SIZE    0x70190
#define PLANE_SURF    0x7019C      /* writing it makes the plane changes take effect */
#define PS1_CTRL      0x68180
#define PS1_WIN_POS   0x68170
#define PS1_WIN_SZ    0x68174      /* writing it makes the scaler changes take effect */
#define PS1_VPHASE    0x68188
#define PS1_HPHASE    0x68194
#define PS2_CTRL      0x68280
#define PS_ENABLE     0x80000000UL
#define PS_BINDING    0x0E000000UL /* 0 = the whole pipe */
#define PS_ON         0x90000000UL /* enabled, bound to the pipe, high quality, medium filter */

#define REG(r) m[(r) / 4]

typedef struct { BV_U32 src, stride, size, ctrl, pos, win, vphase, hphase; } Setting;

static volatile BV_U32 *m;
static BV_U32 isOurs, panelW, panelH;
static volatile BV_U32 chosenSerial;
static BV_U32 shownSerial;
static Setting firmware, mine;

void bv_scale_select(BV_U32 w, BV_U32 h)
{
    BV_U32 x, y, ww, wh;

    if (!panelW || !w || !h) return;
    mine.src = ((w - 1) << 16) | (h - 1);
    mine.stride = w * 4 / 64;
    mine.size = ((h - 1) << 16) | (w - 1);
    mine.ctrl = mine.pos = mine.win = mine.vphase = mine.hphase = 0;       /* scaler off */
    if (w != panelW || h != panelH) {
        bv_fit_window(w, h, panelW, panelH, &x, &y, &ww, &wh);
        mine.ctrl = PS_ON;
        mine.pos = (x << 16) | y;
        mine.win = (ww << 16) | wh;
        mine.vphase = bv_fit_phase(h, wh);
        mine.hphase = bv_fit_phase(w, ww);
    }
    chosenSerial++;
}

BV_U32 bv_scale_init(volatile BV_U32 *mmio, const BV_ModeInfo *fw, int many, int mayChoose,
                     BV_U32 w[BV_SCALE_MODES], BV_U32 h[BV_SCALE_MODES])
{
    PSZ s = 0;
    BV_U32 pw, ph, x, y, n;

    m = 0;
    panelW = panelH = 0;
    isOurs = 0;
    if (!mmio || fw->bpp != 32) return 0;
    m = mmio;
    pw = (REG(HTOTAL_EDP) & 0x1FFF) + 1;
    ph = (REG(VTOTAL_EDP) & 0x1FFF) + 1;
    firmware.src = REG(PIPESRC);
    firmware.stride = REG(PLANE_STRIDE);
    firmware.size = REG(PLANE_SIZE);
    firmware.ctrl = REG(PS1_CTRL);
    firmware.pos = REG(PS1_WIN_POS);
    firmware.win = REG(PS1_WIN_SZ);
    firmware.vphase = REG(PS1_VPHASE);
    firmware.hphase = REG(PS1_HPHASE);
    /* only the internal panel, fed by pipe A, showing exactly what was detected */
    if (!(REG(TRANSCONF_EDP) & 0x80000000UL) || !(REG(DDI_FUNC_EDP) & 0x80000000UL) ||
        (REG(DDI_FUNC_EDP) & 0x7000) || pw < 640 || pw > 4096 || (pw & 15) || ph < 400 ||
        firmware.src != (((fw->width - 1) << 16) | (fw->height - 1)) ||
        firmware.size != (((fw->height - 1) << 16) | (fw->width - 1)) ||
        firmware.stride != fw->bytesPerLine / 64 || (REG(PS2_CTRL) & PS_ENABLE) ||
        ((firmware.ctrl & PS_ENABLE) ? (firmware.ctrl & PS_BINDING) != 0
                                     : fw->width != pw || fw->height != ph)) {
        bv_note3("scale: unexpected registers: src stride scaler", firmware.src, firmware.stride, firmware.ctrl);
        m = 0;
        return 0;
    }

    if (mayChoose && DosScanEnv((PSZ)"BANANA_MODE", &s) == 0 && s &&
        bv_fit_parse((const char *)s, pw, ph, &x, &y)) {
        w[0] = x;
        h[0] = y;
        n = 1;
    } else {
        if (mayChoose && s) bv_note3("scale: this size is not offered on a panel of", (pw << 16) | ph, 0, 0);
        n = bv_fit_list(pw, ph, w, h, many ? BV_SCALE_MODES : 1);
    }
    panelW = pw;
    panelH = ph;
    bv_scale_select(w[0], h[0]);
    bv_note3("scale: firmware picture, panel, sizes on offer", (fw->width << 16) | fw->height,
             (pw << 16) | ph, n);
    return n;
}

static void write_setting(const Setting *v)
{
    BV_U32 surf = REG(PLANE_SURF);

    REG(PIPESRC) = v->src;
    REG(PLANE_STRIDE) = v->stride;
    REG(PLANE_SIZE) = v->size;
    REG(PS1_CTRL) = v->ctrl;
    if (v->ctrl) {
        REG(PS1_VPHASE) = v->vphase;
        REG(PS1_HPHASE) = v->hphase;
    }
    REG(PS1_WIN_POS) = v->pos;
    REG(PS1_WIN_SZ) = v->win;
    REG(PLANE_SURF) = surf;
}

void bv_scale_show(int ours)
{
    BV_U32 serial = chosenSerial;

    if (!m) return;
    if ((BV_U32)(ours != 0) == isOurs && (!isOurs || serial == shownSerial)) return;
    isOurs = ours != 0;
    shownSerial = serial;
    write_setting(isOurs ? &mine : &firmware);
    bv_note3("scale: ours, pipe source, scaler", isOurs, REG(PIPESRC), REG(PS1_CTRL));
}
