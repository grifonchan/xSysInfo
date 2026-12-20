// SPDX-License-Identifier: BSD-2-Clause
// SPDX-FileCopyrightText: 2025 Matthias Heinrichs

/*
 * xSysInfo - cpu header
 * this is a bunch of simple asm-functions, which cannot be done in C
 */

#ifndef CPU_H
#define CPU_H

#define ASM_CPU_68000 1
#define ASM_CPU_68010 2
#define ASM_CPU_68020 3
#define ASM_CPU_68EC020 4
#define ASM_CPU_68030 5
#define ASM_CPU_68EC030 6
#define ASM_CPU_68040 7
#define ASM_CPU_68LC040 8
#define ASM_CPU_68EC040 9
#define ASM_CPU_68060 10
#define ASM_CPU_68EC060 11
#define ASM_CPU_68LC060 12
#define ASM_CPU_68080 13
#define ASM_CPU_EMU 14
#define ASM_CPU_UNKNOWN  15

#define ASM_FPU_NONE 0
#define ASM_FPU_68881 1
#define ASM_FPU_68882 2
#define ASM_FPU_68040 3
#define ASM_FPU_68060 4
#define ASM_FPU_68080 5
#define ASM_FPU_UNKNOWN 6


#ifndef __ELF__
ULONG GetCPUReg(void);
ULONG SetCPUReg( ULONG value __asm("d0"));
ULONG GetCacheBits(void);
ULONG SetCacheBits( ULONG value __asm("d1"),ULONG mask __asm("d2")) ;
ULONG GetCPU060(void);
ULONG GetVBR(void);
ULONG GetSSP(void);
ULONG GetMMU( ULONG cpuType __asm("d0"));
/* Read TC only: -1 unknown/unsupported, 0 disabled, 1 enabled. */
LONG GetMMUTranslation(ULONG cpuType __asm("d0"));
UBYTE GetRamseyRev(void);
UBYTE GetRamseyCtrl(void);
ULONG RunRamseyProbe(void);
void ProbeClockInterrupt(void);
double DoFlops( ULONG loops __asm("d0"), ULONG fpuType __asm("d1"));
#else
/*
 * The FamiOS build uses an ELF compiler, which has neither the leading
 * underscore of cpu.S's symbols nor register parameters. Name the symbols
 * and load the registers explicitly; the routines themselves are the same.
 */
ULONG GetCPUReg(void) __asm__("_GetCPUReg");
ULONG GetCacheBits(void) __asm__("_GetCacheBits");
ULONG GetCPU060(void) __asm__("_GetCPU060");
ULONG GetVBR(void) __asm__("_GetVBR");
ULONG GetSSP(void) __asm__("_GetSSP");
UBYTE GetRamseyRev(void) __asm__("_GetRamseyRev");
UBYTE GetRamseyCtrl(void) __asm__("_GetRamseyCtrl");
ULONG RunRamseyProbe(void) __asm__("_RunRamseyProbe");
void ProbeClockInterrupt(void) __asm__("_ProbeClockInterrupt");
/* Called from cpu.S. */
ULONG sample_ramsey_refreshes(void) __asm__("_sample_ramsey_refreshes");

#define CPU_CALL_D0(name) \
    static inline ULONG name(ULONG value) \
    { \
        register ULONG d0 __asm__("d0") = value; \
        __asm__ volatile("jsr _" #name : "+d"(d0) : \
                         : "d1", "a0", "a1", "cc", "memory"); \
        return d0; \
    }
CPU_CALL_D0(SetCPUReg)
CPU_CALL_D0(GetMMU)
/* Read TC only: -1 unknown/unsupported, 0 disabled, 1 enabled. */
CPU_CALL_D0(GetMMUTranslation)
#undef CPU_CALL_D0

static inline ULONG SetCacheBits(ULONG value, ULONG mask)
{
    register ULONG d0 __asm__("d0");
    register ULONG d1 __asm__("d1") = value;
    register ULONG d2 __asm__("d2") = mask;
    __asm__ volatile("jsr _SetCacheBits" : "=d"(d0), "+d"(d1), "+d"(d2) :
                     : "a0", "a1", "cc", "memory");
    return d0;
}

/* The result stays in fp0; every caller only times the loop. */
static inline void DoFlops(ULONG loops, ULONG fpuType)
{
    register ULONG d0 __asm__("d0") = loops;
    register ULONG d1 __asm__("d1") = fpuType;
    __asm__ volatile("jsr _DoFlops" : "+d"(d0), "+d"(d1) :
                     : "a0", "a1", "cc", "memory");
}
#endif

#endif /* CPU_H */
