// SPDX-License-Identifier: BSD-2-Clause
// SPDX-FileCopyrightText: 2026 xSysInfo contributors
/* libc.c built on the PC under other names and compared with the PC's own C
 * library: tests/run.sh. Needs a 32-bit long, so it is built with -m32. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <limits.h>
int x_snprintf(char *, size_t, const char *, ...);
void *x_memmove(void *, const void *, size_t);
int x_strcmp(const char *, const char *), x_strncmp(const char *, const char *, size_t);
int x_memcmp(const void *, const void *, size_t);
char *x_strncpy(char *, const char *, size_t), *x_strncat(char *, const char *, size_t);
char *x_strchr(const char *, int), *x_strrchr(const char *, int), *x_strstr(const char *, const char *);
size_t x_strspn(const char *, const char *), x_strcspn(const char *, const char *);
uint64_t xs_divide(uint64_t, uint64_t, uint64_t *), xs_multiply(uint64_t, uint64_t);
static long failures, checks;
static void ok(int good, const char *what) { checks++; if (!good && failures++ < 20) printf("FAILED %s\n", what); }
static uint32_t seed = 1;
static uint32_t rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
#define SAME(...) do { char a[200], b[200]; size_t room; for (room = 0; room < 60; room += 7) { \
    memset(a, 'Z', 200); memset(b, 'Z', 200); \
    int x = snprintf(a, room, __VA_ARGS__), y = x_snprintf(b, room, __VA_ARGS__); \
    ok(x == y && !memcmp(a, b, 200), #__VA_ARGS__); } } while (0)
int main(void)
{
    static const uint32_t v[] = {0, 1, 7, 9, 10, 15, 16, 99, 255, 4096, 65535, 65536, 1000000, 0x7fffffff, 0x80000000u, 0xffffffffu};
    static const char *const s[] = {"", "A", "68060", "identify.library", "a long text that passes every field's width"};
    for (unsigned i = 0; i < sizeof v / sizeof *v; i++) {
        unsigned long l = v[i]; unsigned u = v[i]; int d = (int)v[i]; long ld = (long)v[i];
        SAME("%02lu", l); SAME("%02lx", l); SAME("%02lX", l); SAME("%02u", u); SAME("%02x", u); SAME("%02X", u);
        SAME("%03lu", l); SAME("%04lx", l); SAME("%04lX", l); SAME("%04u", u); SAME("%04X", u); SAME("%08lx", l);
        SAME("%08lX", l); SAME("%08X", u); SAME("%2X", u); SAME("%d|%ld|%lu|%u|%X", d, ld, l, u, u);
        SAME("%-8lu|%8ld|%+d|% d|%.5d|%8.3lx|%#lx|%-5d|", l, ld, d, d, d, l, l, d); SAME("%hd %hu", (short)d, (unsigned short)u);
        SAME("%c%%%c", 'a' + (int)i, 'z');
    }
    for (unsigned i = 0; i < 5; i++) {
        SAME("%s", s[i]); SAME("%-10s|%-12s|%-13s|%-16s|%-20s|%-5s|%-8s|", s[i], s[i], s[i], s[i], s[i], s[i], s[i]);
        SAME("%.6s|%10s|%.*s|%*s", s[i], s[i], (int)i, s[i], (int)i * 5 - 10, s[i]);
        for (unsigned j = 0; j < 5; j++) {
            char a[100], b[100];
            ok((strcmp(s[i], s[j]) > 0) == (x_strcmp(s[i], s[j]) > 0) && (!strcmp(s[i], s[j])) == (!x_strcmp(s[i], s[j])), "strcmp");
            ok((!strncmp(s[i], s[j], j)) == (!x_strncmp(s[i], s[j], j)), "strncmp");
            ok(strstr(s[i], s[j]) == x_strstr(s[i], s[j]), "strstr");
            ok(strspn(s[i], "a ident") == x_strspn(s[i], "a ident") && strcspn(s[i], ".0f") == x_strcspn(s[i], ".0f"), "strspn");
            ok(strchr(s[i], 'i') == x_strchr(s[i], 'i') && strrchr(s[i], 'i') == x_strrchr(s[i], 'i') && strchr(s[i], 0) == x_strchr(s[i], 0), "strchr");
            memset(a, 1, 100); memset(b, 1, 100);
            strncpy(a, s[i], 5 * j); x_strncpy(b, s[i], 5 * j); ok(!memcmp(a, b, 100), "strncpy");
            strcpy(a, "ab"); strcpy(b, "ab"); strncat(a, s[i], j * 3); x_strncat(b, s[i], j * 3); ok(!strcmp(a, b), "strncat");
        }
    }
    for (int i = 0; i < 2000; i++) {
        unsigned char a[80], b[80]; unsigned f = rnd() % 40, t = rnd() % 40, n = rnd() % 40;
        for (int k = 0; k < 80; k++) a[k] = b[k] = (unsigned char)rnd();
        memmove(a + t, a + f, n); x_memmove(b + t, b + f, n); ok(!memcmp(a, b, 80) && !x_memcmp(a, b, 80), "memmove");
    }
    for (long i = 0; i < 2000000; i++) {
        uint64_t a = ((uint64_t)rnd() << 32 | rnd()) >> rnd() % 64, b = ((uint64_t)rnd() << 32 | rnd()) >> rnd() % 64, r;
        if (b) { uint64_t q = xs_divide(a, b, &r); ok(q == a / b && r == a % b, "divide"); }
        ok(xs_multiply(a, b) == a * b, "multiply");
    }
    printf("libc_test: %ld checks, %ld failures\n", checks, failures);
    return failures != 0;
}
