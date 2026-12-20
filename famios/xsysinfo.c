// SPDX-License-Identifier: BSD-2-Clause
// SPDX-FileCopyrightText: 2025-2026 xSysInfo contributors

/*
 * xSysInfo for FamiOS - start, arguments, detection and Shell reports
 *
 * The detection and report engine is the classic program's (../src). The
 * window is in window.c.
 */

#include <string.h>

#include <workbench/startup.h>
#include <workbench/workbench.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/icon.h>
#include <proto/intuition.h>

#include "core/core.h"

#include "xsysinfo.h"
#include "hardware.h"
#include "software.h"
#include "memory.h"
#include "boards.h"
#include "drives.h"
#include "scsi.h"
#include "benchmark.h"
#include "busclock.h"
#include "wdprobe.h"
#include "print.h"
#include "locale_str.h"
#include "debug.h"
#include "window.h"

/* Kept in the file because the window shows its last part. */
static const char version_string[] =
    "$VER: " XSYSINFO_NAME " " XSYSINFO_VERSION " (" XSYSINFO_DATE ")";

struct ExecBase *SysBase;
struct DosLibrary *DOSBase;
struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
struct Library *LayersBase;
struct Library *IconBase;
struct Library *AslBase;
struct Library *IdentifyBase;

/* What the engine expects from its frontend. */
BOOL g_debug_enabled = FALSE;
AppContext app_context;
AppContext *app = &app_context;

enum { ARG_DEBUG, ARG_BRIEF, ARG_FULL, ARG_WHICH, ARG_SCSI, ARG_SCREEN, ARG_COUNT };
static const struct ArgHelp arg_help[] = {
    {"DEBUG", "prints what the program is doing, step by step"},
    {"BRIEF", "runs the benchmarks and prints the short report, without a window"},
    {"FULL", "measures memory and drives too and prints the whole report"},
    {"WHICH", "prints a report in the style of WhichAmiga"},
    {"SCSI", "also measures the clock of the A3000's SCSI controller,\nwhich must be idle"},
    {"SCREEN", ARGS_SCREEN_HELP},
    {NULL, NULL}
};
static const char *const arg_examples[] = {
    "xSysInfo", "xSysInfo FULL >RAM:xsysinfo.txt", "xSysInfo SCREEN=OWN", NULL
};
static const struct ArgSpec arg_spec = {
    XSYSINFO_NAME, "Shows what is inside this Amiga and how fast it is.",
    "DEBUG/S,BRIEF/S,FULL/S,WHICH/S,SCSI/S,SCREEN/K", arg_help, arg_examples
};

/* Reports in a redirected file must not overtake buffered DOS output. */
static void flush_output(BPTR output)
{
    if (output) Flush(output);
}

/* The icon's DEBUG and SCSI tooltypes, as in the classic program. */
static void read_tooltypes(struct WBStartup *startup, LONG *arguments)
{
    struct DiskObject *icon;
    BPTR old;

    if (!IconBase || !startup->sm_NumArgs) return;
    old = CurrentDir(startup->sm_ArgList[0].wa_Lock);
    icon = GetDiskObject((STRPTR)startup->sm_ArgList[0].wa_Name);
    CurrentDir(old);
    if (!icon) return;
    if (icon->do_ToolTypes) {
        arguments[ARG_DEBUG] = FindToolType(icon->do_ToolTypes, (STRPTR)"DEBUG") != NULL;
        arguments[ARG_SCSI] = FindToolType(icon->do_ToolTypes, (STRPTR)"SCSI") != NULL;
    }
    FreeDiskObject(icon);
}

static const char *probe_scsi_controller(BOOL *stop)
{
    const WDProbeStatus result = probe_wd_controller();

    *stop = result == WD_PROBE_RESTORE_FAILED;
    switch (result) {
    case WD_PROBE_OK:
    case WD_PROBE_NOT_APPLICABLE: return NULL;
    case WD_PROBE_BUSY:           return get_string(MSG_WD_BUSY);
    case WD_PROBE_UNAVAILABLE:    return get_string(MSG_WD_UNAVAILABLE);
    case WD_PROBE_CLOCK_FAILED:   return get_string(MSG_WD_CLOCK_FAILED);
    case WD_PROBE_RESTORE_FAILED: return get_string(MSG_WD_RESTORE_FAILED);
    default:                      return get_string(MSG_WD_FAILED);
    }
}

/* Everything the report and the pages show, in the classic program's order.
 * Without a splash screen open the steps do nothing. */
static BOOL detect_system(BOOL scsi, const char **warning)
{
    enum { STEPS = 6 };

    splash_step(0, STEPS, "Looking at the hardware");
    if (!detect_hardware()) {
        *warning = "Failed to detect hardware";
        return FALSE;
    }
    splash_step(1, STEPS, "Listing the system software");
    enumerate_all_software();
    splash_step(2, STEPS, "Listing memory and boards");
    enumerate_memory_regions();
    enumerate_boards();
    splash_step(3, STEPS, "Measuring the bus");
    if (!init_timer()) {
        *warning = "Failed to initialize timer";
        return FALSE;
    }
    measure_bus_frequency();
    if (scsi) {
        BOOL stop;

        /* Redirected output may be on a disk of the controller under test. */
        flush_output(Output());
        *warning = probe_scsi_controller(&stop);
        if (stop) return FALSE;
    }
    splash_step(4, STEPS, "Listing the drives");
    enumerate_drives();
    splash_step(STEPS, STEPS, NULL);
    return TRUE;
}

/* The drives and regions the classic program measures for FULL. */
static void measure_everything(void)
{
    ULONG i;

    for (i = 0; i < memory_regions.count; i++)
        measure_memory_speed(i);
    for (i = 0; i < drive_list.count; i++) {
        const DriveInfo *drive = &drive_list.drives[i];

        if (drive->is_valid && drive->handler_name[0] &&
            drive->disk_state != DISK_NO_DISK &&
            drive->disk_state != DISK_UNREADABLE)
            measure_drive_speed(i);
    }
}

static int print_report(ReportFormat format)
{
    const BPTR output = Output();

    if (format == REPORT_WHICH) measure_processor_frequencies();
    else run_benchmarks();
    if (format == REPORT_FULL) measure_everything();
    flush_output(output);
    if (output && export_report_to_handle(output, format)) return RETURN_OK;
    Printf("Failed to export report\n");
    return RETURN_FAIL;
}

/* The program with its window. */
static int show_window(BOOL scsi, const char *warning)
{
    static const struct SplashInfo splash = {
        XSYSINFO_NAME, XSYSINFO_VERSION, "What is inside this Amiga, and how fast",
        "(C) 2025-2026 Stefan Reinauer"
    };
    const char *problem = NULL;
    int result = RETURN_OK;

    if (app_begin(XSYSINFO_NAME, APP_NORMAL, NULL)) {
        splash_open(NULL, &splash);
        if (!detect_system(scsi, &problem)) {
            splash_cancel();
            ask_yes(NULL, XSYSINFO_NAME, problem, "OK");
            result = RETURN_FAIL;
        } else if (!window_run(version_string + sizeof("$VER: " XSYSINFO_NAME " ") - 1,
                              problem ? problem : warning)) {
            splash_cancel();
            ask_yes(NULL, XSYSINFO_NAME, get_string(MSG_ERR_NO_WINDOW), "OK");
            result = RETURN_FAIL;
        }
    }
    app_end();
    return result;
}

/*
 * The window needs about 5 KB of stack (measured), and a Shell may give only
 * 4 KB: then it runs on a stack of its own. The reports need 1.5 KB.
 *
 * The call is in assembly because no local variable can be reached while the
 * stacks are exchanged; -732 is exec's StackSwap().
 */
enum { WINDOW_STACK = 32768 };

int call_on_stack(struct StackSwapStruct *stack, int (*function)(void));
__asm__(
    "    .text\n"
    "    .even\n"
    "    .globl call_on_stack\n"
    "call_on_stack:\n"
    "    movem.l %d2/%a2/%a3/%a6,-(%sp)\n"
    "    move.l  20(%sp),%a2\n"
    "    move.l  24(%sp),%a3\n"
    "    move.l  SysBase,%a6\n"
    "    move.l  %a2,%a0\n"
    "    jsr     -732(%a6)\n"
    "    jsr     (%a3)\n"
    "    move.l  %d0,%d2\n"
    "    move.l  %a2,%a0\n"
    "    jsr     -732(%a6)\n"
    "    move.l  %d2,%d0\n"
    "    movem.l (%sp)+,%d2/%a2/%a3/%a6\n"
    "    rts\n");

static BOOL window_scsi;
static const char *window_warning;

static int show_window_again(void)
{
    return show_window(window_scsi, window_warning);
}

static int show_window_with_room(struct Process *self, BOOL scsi, const char *warning)
{
    struct StackSwapStruct stack;
    UBYTE *room;
    int result;

    if ((ULONG)self->pr_Task.tc_SPUpper - (ULONG)self->pr_Task.tc_SPLower >= WINDOW_STACK)
        return show_window(scsi, warning);
    room = AllocVec(WINDOW_STACK, MEMF_ANY);
    if (!room) {
        Printf("Not enough memory\n");
        return RETURN_FAIL;
    }
    stack.stk_Lower = room;
    stack.stk_Upper = (ULONG)(room + WINDOW_STACK);
    stack.stk_Pointer = room + WINDOW_STACK;
    window_scsi = scsi;
    window_warning = warning;
    result = call_on_stack(&stack, show_window_again);
    FreeVec(room);
    return result;
}

static int program(struct Process *self, struct WBStartup *startup)
{
    static LONG arguments[ARG_COUNT];
    const char *warning = NULL;
    struct RDArgs *read = NULL;
    int quit = 0, result = RETURN_OK;
    BOOL report;

    /* INFO and the like for a copy that is already open. */
    if (!startup && app_shell_command(XSYSINFO_NAME, NULL)) return RETURN_OK;
    if (startup) read_tooltypes(startup, arguments);
    else read = args_read(&arg_spec, arguments, ARG_COUNT, &quit);
    if (quit) return RETURN_OK;

    g_debug_enabled = arguments[ARG_DEBUG] != 0;
    report = arguments[ARG_BRIEF] || arguments[ARG_FULL] || arguments[ARG_WHICH];
    if (!init_debug_output(startup != NULL)) warning = "Cannot open RAM:xSysInfo.log";
    init_locale();
    if (!IdentifyBase)
        IdentifyBase = OpenLibrary((CONST_STRPTR)"PROGDIR:Libs/identify.library",
                                   MIN_IDENTIFY_VERSION);
    app->IdentifyBase = IdentifyBase;
    app->bar_scale = SCALE_EXPAND;

    if (report) {
        if (!detect_system(arguments[ARG_SCSI] != 0, &warning)) {
            Printf("%s\n", warning);
            result = RETURN_FAIL;
        } else {
            if (warning) Printf("%s\n", warning);
            result = print_report(arguments[ARG_FULL] ? REPORT_FULL :
                                  arguments[ARG_WHICH] ? REPORT_WHICH : REPORT_BRIEF);
            if (warning && result == RETURN_OK) result = RETURN_WARN;
        }
    } else {
        args_screen((const char *)arguments[ARG_SCREEN]);
        result = show_window_with_room(self, arguments[ARG_SCSI] != 0, warning);
    }

    cleanup_timer();
    free_software_lists();
    free_board_list();
    free_memory_regions();
    free_drive_list();
    free_scsi_device_list();
    cleanup_locale();
    cleanup_debug_output();
    args_free(read);
    return result;
}

static const struct ProgramLibrary libraries[] = {
    {"layers.library", 39, &LayersBase, 0},
    {"icon.library", 39, &IconBase, 0},
    {"asl.library", 38, &AslBase, 0},
    {"identify.library", MIN_IDENTIFY_VERSION, &IdentifyBase, 0},
    {NULL, 0, NULL, 0}
};
PROGRAM(libraries, program)
