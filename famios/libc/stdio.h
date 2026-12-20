/* SPDX-License-Identifier: BSD-2-Clause */
/* SPDX-FileCopyrightText: 2026 xSysInfo contributors */
/* Only formatting into memory: see ../libc.c. The engine writes its files
 * and its Shell output with dos.library. */
#ifndef XS_STDIO_H
#define XS_STDIO_H
#include <stdarg.h>
#include <stddef.h>
#include <string.h>
int snprintf(char *to, size_t room, const char *format, ...) __attribute__((format(printf, 3, 4)));
int vsnprintf(char *to, size_t room, const char *format, va_list args);
#endif
