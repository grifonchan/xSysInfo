// SPDX-License-Identifier: BSD-2-Clause
// SPDX-FileCopyrightText: 2026 xSysInfo contributors

/*
 * xSysInfo for FamiOS - the C library calls of the shared engine
 *
 * FamiOS programs are linked without a C library, libgcc or amiga.lib. The
 * engine in ../src is shared with the classic program and keeps using the
 * few standard calls below. The frontend (xsysinfo.c, window.c) uses the
 * FamiOS core instead.
 *
 * tests/libc_test.c compares this file with the PC's C library.
 */

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Memory and strings                                                  */
/* ------------------------------------------------------------------ */

void *memcpy(void *to, const void *from, size_t n)
{
    unsigned char *d = to;
    const unsigned char *s = from;

    if (!(((uintptr_t)d | (uintptr_t)s) & 3)) {
        for (; n >= 4; n -= 4, d += 4, s += 4)
            *(uint32_t *)(void *)d = *(const uint32_t *)(const void *)s;
    }
    while (n--) *d++ = *s++;
    return to;
}

void *memmove(void *to, const void *from, size_t n)
{
    unsigned char *d = to;
    const unsigned char *s = from;

    if (d <= s)
        while (n--) *d++ = *s++;
    else
        while (n--) d[n] = s[n];
    return to;
}

void *memset(void *to, int value, size_t n)
{
    unsigned char *d = to;

    while (n--) *d++ = (unsigned char)value;
    return to;
}

int memcmp(const void *one, const void *two, size_t n)
{
    const unsigned char *a = one, *b = two;

    for (; n; n--, a++, b++)
        if (*a != *b) return *a - *b;
    return 0;
}

size_t strlen(const char *text)
{
    const char *end = text;

    while (*end) end++;
    return (size_t)(end - text);
}

char *strcpy(char *to, const char *from)
{
    char *d = to;

    while ((*d++ = *from++)) ;
    return to;
}

char *strncpy(char *to, const char *from, size_t n)
{
    size_t i = 0;

    for (; i < n && from[i]; i++) to[i] = from[i];
    for (; i < n; i++) to[i] = 0;
    return to;
}

char *strncat(char *to, const char *from, size_t n)
{
    char *d = to + strlen(to);

    while (n-- && *from) *d++ = *from++;
    *d = 0;
    return to;
}

int strncmp(const char *one, const char *two, size_t n)
{
    for (; n; n--, one++, two++) {
        if (*one != *two)
            return (unsigned char)*one - (unsigned char)*two;
        if (!*one) break;
    }
    return 0;
}

int strcmp(const char *one, const char *two)
{
    while (*one && *one == *two) one++, two++;
    return (unsigned char)*one - (unsigned char)*two;
}

char *strchr(const char *text, int c)
{
    for (;; text++) {
        if (*text == (char)c) return (char *)text;
        if (!*text) return NULL;
    }
}

char *strrchr(const char *text, int c)
{
    const char *found = NULL;

    for (;; text++) {
        if (*text == (char)c) found = text;
        if (!*text) return (char *)found;
    }
}

char *strstr(const char *text, const char *part)
{
    const size_t n = strlen(part);

    for (;; text++) {
        if (!strncmp(text, part, n)) return (char *)text;
        if (!*text) return NULL;
    }
}

size_t strspn(const char *text, const char *set)
{
    size_t n = 0;

    while (text[n] && strchr(set, text[n])) n++;
    return n;
}

size_t strcspn(const char *text, const char *set)
{
    size_t n = 0;

    while (text[n] && !strchr(set, text[n])) n++;
    return n;
}

/* ------------------------------------------------------------------ */
/* Formatting: %d %i %u %x %X %c %s %p %%, with flags, width, precision, */
/* h, l and z. No floating point and no 64-bit values.                 */
/* ------------------------------------------------------------------ */

typedef struct { char *to; size_t room, length; } Sink;

static void put(Sink *sink, char c)
{
    if (sink->length + 1 < sink->room) sink->to[sink->length] = c;
    sink->length++;
}

static void pad(Sink *sink, char c, int count)
{
    while (count-- > 0) put(sink, c);
}

int vsnprintf(char *to, size_t room, const char *format, va_list args)
{
    Sink sink = { to, room, 0 };

    for (; *format; format++) {
        char digits[12];
        const char *text = digits, *prefix = "";
        int left = 0, zero = 0, plus = 0, space = 0, alternate = 0;
        int width = 0, precision = -1, size = 0, length = 0, zeros = 0;
        unsigned long value;

        if (*format != '%') { put(&sink, *format); continue; }
        for (format++;; format++) {
            if (*format == '-') left = 1;
            else if (*format == '0') zero = 1;
            else if (*format == '+') plus = 1;
            else if (*format == ' ') space = 1;
            else if (*format == '#') alternate = 1;
            else break;
        }
        if (*format == '*') {
            width = va_arg(args, int);
            if (width < 0) left = 1, width = -width;
            format++;
        } else while (*format >= '0' && *format <= '9')
            width = width * 10 + *format++ - '0';
        if (*format == '.') {
            precision = 0;
            if (*++format == '*') precision = va_arg(args, int), format++;
            else while (*format >= '0' && *format <= '9')
                precision = precision * 10 + *format++ - '0';
        }
        while (*format == 'l' || *format == 'h' || *format == 'z')
            size = *format++;

        switch (*format) {
        case 'c':
            digits[0] = (char)va_arg(args, int);
            length = 1;
            zero = 0;
            break;
        case 's':
            text = va_arg(args, const char *);
            if (!text) text = "(null)";
            while ((precision < 0 || length < precision) && text[length]) length++;
            zero = 0;
            break;
        case 'd': case 'i': case 'u': case 'x': case 'X': case 'p': {
            const int is_signed = *format == 'd' || *format == 'i';
            const unsigned base = is_signed || *format == 'u' ? 10 : 16;
            const char *set = *format == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
            char *d = digits + sizeof(digits);

            if (*format == 'p') value = (unsigned long)(uintptr_t)va_arg(args, void *), alternate = 1;
            else if (size == 'l') value = va_arg(args, unsigned long);
            else if (size == 'z') value = (unsigned long)va_arg(args, size_t);
            else if (is_signed) value = (unsigned long)(long)va_arg(args, int);
            else value = va_arg(args, unsigned int);
            if (size == 'h') value = is_signed ? (unsigned long)(long)(short)value : (unsigned short)value;
            if (is_signed) {
                if ((long)value < 0) prefix = "-", value = 0UL - value;
                else if (plus) prefix = "+";
                else if (space) prefix = " ";
            } else if (alternate && base == 16 && value) {
                prefix = *format == 'X' ? "0X" : "0x";
            }
            if (value || precision) {
                do *--d = set[value % base]; while ((value /= base));
            }
            text = d;
            length = (int)(digits + sizeof(digits) - d);
            if (precision >= 0) {
                zero = 0;
                if (precision > length) zeros = precision - length;
            }
            break;
        }
        case '%':
            put(&sink, '%');
            continue;
        case 0:
            format--;
            continue;
        default:        /* an unknown conversion shows as written */
            put(&sink, '%');
            put(&sink, *format);
            continue;
        }

        {
            const int used = (int)strlen(prefix) + zeros + length;
            int i;

            if (zero && !left && width > used) zeros += width - used, width = 0;
            if (!left) pad(&sink, ' ', width - used);
            for (i = 0; prefix[i]; i++) put(&sink, prefix[i]);
            pad(&sink, '0', zeros);
            for (i = 0; i < length; i++) put(&sink, text[i]);
            if (left) pad(&sink, ' ', width - used);
        }
    }
    if (room) to[sink.length < room ? sink.length : room - 1] = 0;
    return (int)sink.length;
}

int snprintf(char *to, size_t room, const char *format, ...)
{
    va_list args;
    int length;

    va_start(args, format);
    length = vsnprintf(to, room, format, args);
    va_end(args);
    return length;
}

/* ------------------------------------------------------------------ */
/* 64-bit division (no libgcc). Long division bit by bit: it is used    */
/* only to work results out, never inside a timed loop.                */
/* ------------------------------------------------------------------ */

typedef union { uint64_t whole; struct {
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    uint32_t high, low;
#else
    uint32_t low, high;
#endif
} part; } Wide;

uint64_t xs_divide(uint64_t value, uint64_t by, uint64_t *rest)
{
    Wide n = { value }, d = { by }, r = { 0 };
    int bit;

    if (!d.part.high && !n.part.high && d.part.low) {
        r.part.low = n.part.low % d.part.low;
        n.part.low /= d.part.low;
        if (rest) *rest = r.whole;
        return n.whole;
    }
    for (bit = 0; bit < 64; bit++) {
        const uint32_t carry = r.part.high >> 31;

        r.part.high = r.part.high << 1 | r.part.low >> 31;
        r.part.low = r.part.low << 1 | n.part.high >> 31;
        n.part.high = n.part.high << 1 | n.part.low >> 31;
        n.part.low <<= 1;
        if (carry || r.part.high > d.part.high ||
            (r.part.high == d.part.high && r.part.low >= d.part.low)) {
            const uint32_t borrow = r.part.low < d.part.low;

            r.part.low -= d.part.low;
            r.part.high -= d.part.high + borrow;
            n.part.low |= 1;
        }
    }
    if (rest) *rest = r.whole;
    return n.whole;
}

uint64_t xs_multiply(uint64_t one, uint64_t two)
{
    const Wide a = { one }, b = { two };
    const uint32_t al = a.part.low & 0xffff, ah = a.part.low >> 16;
    const uint32_t bl = b.part.low & 0xffff, bh = b.part.low >> 16;
    const uint32_t low = al * bl, mid = ah * bl + (low >> 16);
    const uint32_t mid2 = al * bh + (mid & 0xffff);
    Wide r;

    r.part.low = mid2 << 16 | (low & 0xffff);
    r.part.high = ah * bh + (mid >> 16) + (mid2 >> 16) +
                  a.part.low * b.part.high + a.part.high * b.part.low;
    return r.whole;
}

#ifndef XS_HOST_TEST

#include <devices/timer.h>
#include <exec/io.h>
#include <exec/memory.h>
#include <exec/ports.h>
#include <proto/exec.h>

uint64_t __udivdi3(uint64_t value, uint64_t by) { return xs_divide(value, by, NULL); }
uint64_t __umoddi3(uint64_t value, uint64_t by)
{
    uint64_t rest;

    xs_divide(value, by, &rest);
    return rest;
}
uint64_t __muldi3(uint64_t one, uint64_t two) { return xs_multiply(one, two); }

/* Each block keeps its size in front, for realloc; eight bytes keep the
 * alignment of the allocator. */
void *malloc(size_t bytes)
{
    ULONG *block;

    if (bytes > 0x7ffffff0UL) return NULL;
    block = AllocVec(bytes + 8, MEMF_ANY);
    if (!block) return NULL;
    block[0] = bytes;
    return block + 2;
}

void free(void *block) { if (block) FreeVec((ULONG *)block - 2); }

void *realloc(void *block, size_t bytes)
{
    void *fresh = malloc(bytes);

    if (fresh && block) {
        const size_t old = ((ULONG *)block)[-2];

        memcpy(fresh, block, old < bytes ? old : bytes);
        free(block);
    }
    return fresh;
}

/* ------------------------------------------------------------------ */
/* amiga.lib's message port and I/O request helpers                    */
/* ------------------------------------------------------------------ */

struct MsgPort *CreatePort(CONST_STRPTR name, LONG priority)
{
    struct MsgPort *port = CreateMsgPort();

    if (port) {
        port->mp_Node.ln_Name = (char *)name;
        port->mp_Node.ln_Pri = (BYTE)priority;
        if (name) AddPort(port);
    }
    return port;
}

void DeletePort(struct MsgPort *port)
{
    if (!port) return;
    if (port->mp_Node.ln_Name) RemPort(port);
    DeleteMsgPort(port);
}

struct IORequest *CreateExtIO(CONST struct MsgPort *port, LONG size)
{
    return port ? CreateIORequest((struct MsgPort *)port, size) : NULL;
}

void DeleteExtIO(struct IORequest *request) { DeleteIORequest(request); }

struct IOStdReq *CreateStdIO(CONST struct MsgPort *port)
{
    return (struct IOStdReq *)CreateExtIO(port, sizeof(struct IOStdReq));
}

void DeleteStdIO(struct IOStdReq *request) { DeleteIORequest(request); }

void NewList(struct List *list)
{
    list->lh_Head = (struct Node *)&list->lh_Tail;
    list->lh_Tail = NULL;
    list->lh_TailPred = (struct Node *)&list->lh_Head;
}

#endif
