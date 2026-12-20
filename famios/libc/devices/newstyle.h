/* SPDX-License-Identifier: BSD-2-Clause */
/* SPDX-FileCopyrightText: 2026 xSysInfo contributors */
/* The New Style Device query, from the public NSD specification (the
 * toolchain's headers lack it). */
#ifndef DEVICES_NEWSTYLE_H
#define DEVICES_NEWSTYLE_H
#include <exec/types.h>
#define NSCMD_DEVICEQUERY   0x4000
#define NSDEVTYPE_TRACKDISK 5
struct NSDeviceQueryResult {
    ULONG nsdqr_DevQueryFormat;
    ULONG nsdqr_SizeAvailable;
    UWORD nsdqr_DeviceType;
    UWORD nsdqr_DeviceSubType;
    APTR  nsdqr_SupportedCommands;
};
#endif
