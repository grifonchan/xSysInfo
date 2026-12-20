/* SPDX-License-Identifier: BSD-2-Clause */
/* SPDX-FileCopyrightText: 2026 xSysInfo contributors */
#ifndef XS_STDLIB_H
#define XS_STDLIB_H
#include <stddef.h>
void *malloc(size_t bytes);
void *realloc(void *block, size_t bytes);
void free(void *block);
#endif
