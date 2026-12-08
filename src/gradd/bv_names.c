/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, OpenGRADD contributors */
/* Copyright (c) 2026, Banana Video contributors */
#include "bv.h"

static const char *const names[BV_CMD_COUNT] = {
    "INIT", "INITPROC", "TERM", "TERMPROC", "QUERYCAPS", "QUERYMODES", "SETMODE",
    "PALETTE", "BITBLT", "LINE", "MOVEPTR", "SETPTR", "SHOWPTR", "VRAM", "REQUESTHW",
    "EVENT", "EXTENSION", "BANK", "TEXT", "USERCAPS", "POLYGON"
};

const char *bv_cmd_name(BV_U32 c)
{
    return c < BV_CMD_COUNT ? names[c] : "INVALID";
}
