/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright (c) 2026, OpenGRADD contributors */
/* Copyright (c) 2026, Banana Video contributors */
#include "bv.h"

/* The one exported function (SPEC 3). */
BV_U32 BV_API HWEntry(BV_U32 gid, BV_U32 command, void *pin, void *pout)
{
    return bv_core_entry(gid, command, pin, pout);
}
