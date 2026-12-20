// SPDX-License-Identifier: BSD-2-Clause
// SPDX-FileCopyrightText: 2026 xSysInfo contributors

#ifndef XSYSINFO_WINDOW_H
#define XSYSINFO_WINDOW_H

/* Opens the window and returns when the user is done with it; false when it
 * could not be opened. warning, or NULL, is shown in the status line. */
int window_run(const char *version, const char *warning);

#endif
