// SPDX-License-Identifier: BSD-2-Clause
// SPDX-FileCopyrightText: 2025 Stefan Reinauer

/* Helpers shared by the engine and every frontend. */

#include <stdio.h>

#include "xsysinfo.h"
#include "hardware.h"

/*
 * Utility: Determine memory location classification
 */
MemoryLocation determine_mem_location(APTR addr)
{
    ULONG address = (ULONG)addr;

    /* ROM area: $F80000-$FFFFFF (256K) or $E00000-$E7FFFF (512K extended) */
    if ((address >= 0xF80000 && address <= 0xFFFFFF) ||
		    (address >= 0xE00000 && address < 0xE80000)) {
        return LOC_ROM;
    }

    /* Chip RAM: $000000-$1FFFFF (2MB max) */
    if (address < 0x200000) {
        return LOC_CHIP_RAM;
    }

    /* 24-bit addressable fast RAM: up to $00FFFFFF */
    if (address < 0x01000000) {
        return LOC_24BIT_RAM;
    }

    /* 32-bit RAM: above $01000000 */
    return LOC_32BIT_RAM;
}

/*
 * Utility: Get location string
 */
const char *get_location_string(MemoryLocation loc)
{
    static char kickstart_size_str[16];

    switch (loc) {
        case LOC_ROM:       return "ROM";
        case LOC_CHIP_RAM:  return "CHIP RAM";
        case LOC_24BIT_RAM: return "24BitRAM";
        case LOC_32BIT_RAM: return "32BitRAM";
        case LOC_KICKSTART:
            snprintf(kickstart_size_str, sizeof(kickstart_size_str),
                     " (%luK) ", (unsigned long)hw_info.kickstart_size);
            return kickstart_size_str;
        default:            return " (\?\?\?) ";
    }
}

/*
 * Utility: Format byte size to human-readable string with fractions
 * Uses fixed-point math (x100) via format_scaled
 */
void format_size(ULONG bytes, char *buffer, ULONG bufsize)
{
    char num_buf[32];
    ULONG scaled;

    if (bytes >= 1024 * 1024 * 1024) {
        scaled = (unsigned long long)bytes * 100ULL /
                 (1024ULL * 1024 * 1024);
        format_scaled(num_buf, sizeof(num_buf), scaled, TRUE);
        snprintf(buffer, bufsize, "%sG", num_buf);
    } else if (bytes >= 1024 * 1024) {
        scaled = (bytes / (1024 * 1024)) * 100 +
                 ((bytes % (1024 * 1024)) * 100) / (1024 * 1024);
        format_scaled(num_buf, sizeof(num_buf), scaled, TRUE);
        snprintf(buffer, bufsize, "%sM", num_buf);
    } else if (bytes >= 1024) {
        scaled = (bytes / 1024) * 100 + ((bytes % 1024) * 100) / 1024;
        format_scaled(num_buf, sizeof(num_buf), scaled, TRUE);
        snprintf(buffer, bufsize, "%sK", num_buf);
    } else {
        snprintf(buffer, bufsize, "%lu", (unsigned long)bytes);
    }
}
