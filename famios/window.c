// SPDX-License-Identifier: BSD-2-Clause
// SPDX-FileCopyrightText: 2026 xSysInfo contributors

/*
 * xSysInfo for FamiOS - the windows
 *
 * The six pages of the classic program's MUI interface in one FamiOS window,
 * with the report, the SCSI devices and the board details in windows of
 * their own. Every value is worked out by the shared engine (../src); this
 * file only lays it out, draws it and passes on what the user does.
 */

#include <stdio.h>
#include <string.h>

#include <graphics/gfxbase.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <libraries/gadtools.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>

#include "core/core.h"
#include "core/core_scrollbar.h"

#include "xsysinfo.h"
#include "benchmark.h"
#include "boards.h"
#include "cache.h"
#include "clock.h"
#include "debug.h"
#include "drives.h"
#include "format.h"
#include "hardware.h"
#include "locale_str.h"
#include "memory.h"
#include "print.h"
#include "scsi.h"
#include "software.h"
#include "window.h"

extern struct Library *AslBase;

/* ------------------------------------------------------------------ */
/* Measures, scaled by the look in use                                 */
/* ------------------------------------------------------------------ */

#define PAD         ui_gap(10)
#define GAP         ui_gap(6)
/* On a screen of 200 or 256 lines the bars take only what their text needs. */
#define BAR_TALL(usual, more) (low ? line_tall + (more) : ui_tall(usual))
#define TAB_TALL    BAR_TALL(30, 6)
#define SUB_TALL    BAR_TALL(28, 6)
#define HEAD_TALL   BAR_TALL(22, 4)
#define TOOL_TALL   BAR_TALL(36, 10)
#define BUTTON_TALL BAR_TALL(24, 6)
#define STATUS_TALL BAR_TALL(30, 9)
#define BUTTON_PAD  ui_gap(12)

enum { PAGE_SOFTWARE, PAGE_HARDWARE, PAGE_SPEED, PAGE_MEMORY, PAGE_DRIVES, PAGE_BOARDS, PAGES };

/* The actions of the menus and of the buttons. */
enum {
    A_REPORT = 1, A_CLOSE, A_QUIT, A_ABOUT, A_BENCHMARKS, A_MEASURE, A_SCSI,
    A_DETAILS, A_PAGE    /* + page; keep it last */
};

static struct Window *window;
static struct RastPort *rp;
static struct TextFont *fixed_font;
static const char *version_text;
static int low;                 /* the screen has few lines */
static LONG line_tall;

static LONG page = PAGE_SOFTWARE;
static char status_line[160];

/* ------------------------------------------------------------------ */
/* Text                                                                */
/* ------------------------------------------------------------------ */

/* The catalogs write the classic program's headings in capitals. On a tab
 * "LIBRARIES" reads better as "Libraries". Short names (CPU, SCSI, HEX) stay as
 * they are, and so does a text with letters outside ASCII, whose character set
 * varies with the catalog. */
static const char *title_case(const char *text, char *to, ULONG room)
{
    ULONG i, start = 0;

    copy_string(to, text, room);
    for (i = 0; to[i]; i++)
        if ((UBYTE)to[i] >= 0x80) return to;
    for (i = 0; ; i++) {
        if (to[i] && to[i] != ' ' && to[i] != '-') continue;
        if (i - start > 4) {
            ULONG k;

            for (k = start + 1; k < i; k++)
                if (to[k] >= 'A' && to[k] <= 'Z') to[k] += 'a' - 'A';
        }
        if (!to[i]) return to;
        start = i + 1;
    }
}

static LONG text_wide(struct RastPort *port, const char *text)
{
    return TextLength(port, (STRPTR)text, strlen(text));
}

/* ------------------------------------------------------------------ */
/* Tabs: fixed pages, so without core_tabs' crosses and plus            */
/* ------------------------------------------------------------------ */

enum { TABS_MOST = 6 };
typedef struct {
    const char *titles[TABS_MOST];
    LONG count, active;
    LONG left, top, right, tall;
    LONG lefts[TABS_MOST], rights[TABS_MOST];
} Tabs;

/* One strip in one case: all of its titles, or none. */
static void title_strip(Tabs *tabs, const LocaleStringID *names, char titles[][32])
{
    LONG i;
    int plain = 1;

    for (i = 0; i < tabs->count; i++) {
        const char *c = get_string(names[i]);

        for (; *c; c++)
            if ((UBYTE)*c >= 0x80) plain = 0;
    }
    for (i = 0; i < tabs->count; i++) {
        if (plain) title_case(get_string(names[i]), titles[i], 32);
        else copy_string(titles[i], get_string(names[i]), 32);
        tabs->titles[i] = titles[i];
    }
}

static Tabs pages, software_tabs, hardware_tabs;
static char software_titles[SOFTWARE_COUNT][32], hardware_titles[HARDWARE_COUNT][32];

static void place_tabs(Tabs *tabs, LONG left, LONG top, LONG right, LONG tall)
{
    LONG i, x = left, wide[TABS_MOST], total = 0;
    const LONG room = right - left + 1;

    for (i = 0; i < tabs->count; i++) {
        wide[i] = text_wide(rp, tabs->titles[i]) + 2 * ui_gap(12);
        total += wide[i];
    }
    for (i = 0; i < tabs->count; i++) {
        if (total > room) wide[i] = wide[i] * room / total;
        tabs->lefts[i] = x;
        x += wide[i];
        tabs->rights[i] = x - 1;
    }
    tabs->left = left;
    tabs->top = top;
    tabs->right = right;
    tabs->tall = tall;
}

static void draw_tabs(const Tabs *tabs, LONG left, LONG right, int lined)
{
    const LONG bottom = tabs->top + tabs->tall - 1;
    LONG i;

    draw_fill(rp, left, tabs->top, right, bottom, pen_back);
    if (lined) draw_rule(rp, left, bottom, right, bottom, pen_line);
    for (i = 0; i < tabs->count; i++) {
        const LONG wide = tabs->rights[i] - tabs->lefts[i] + 1;
        const LONG text = text_wide(rp, tabs->titles[i]);
        const LONG side = text < wide ? (wide - text) / 2 : 1;
        const int open = i == tabs->active;

        draw_text(rp, tabs->titles[i], tabs->lefts[i] + side, tabs->top,
                  tabs->tall - 2, wide - side, open ? pen_text : pen_dim);
        if (open)
            draw_fill(rp, tabs->lefts[i] + 2, bottom - 1, tabs->rights[i] - 2, bottom, pen_accent);
    }
}

static LONG tab_at(const Tabs *tabs, LONG x, LONG y)
{
    if (y < tabs->top || y >= tabs->top + tabs->tall) return -1;
    return button_hit(x, tabs->lefts, tabs->rights, tabs->count);
}

/* ------------------------------------------------------------------ */
/* Tables of labels and values, shown in a core_list                   */
/* ------------------------------------------------------------------ */

typedef struct {
    char label[40];
    char value[80];
    UBYTE control;      /* a CacheSetting shown as a box to tick, or CACHE_NONE */
} InfoRow;

typedef struct {
    InfoRow *rows;
    LONG count, most, label_wide;
    UWORD group;
} InfoTable;

/* Room for an empty row between the groups of the longest hardware page. */
static InfoRow hardware_rows[MAX_HARDWARE_INFO_ROWS + 16], overview_rows[SOFTWARE_OVERVIEW_MAX_ROWS];
static InfoRow memory_rows[MEM_COUNT], drive_rows[16], board_rows[BOARD_FIELD_COUNT];
static InfoTable hardware_table = { hardware_rows, 0, MAX_HARDWARE_INFO_ROWS + 16 };
static InfoTable overview_table = { overview_rows, 0, SOFTWARE_OVERVIEW_MAX_ROWS };
static InfoTable memory_table = { memory_rows, 0, MEM_COUNT };
static InfoTable drive_table = { drive_rows, 0, 16 };
static InfoTable board_table = { board_rows, 0, BOARD_FIELD_COUNT };

static void clear_table(InfoTable *table)
{
    table->count = 0;
    table->label_wide = 0;
    table->group = 0;
}

static InfoRow *add_row(InfoTable *table, const char *label, const char *value)
{
    InfoRow *row;
    LONG wide;

    if (table->count >= table->most) return NULL;
    row = &table->rows[table->count++];
    copy_string(row->label, label, sizeof(row->label));
    copy_string(row->value, value, sizeof(row->value));
    row->control = CACHE_NONE;
    wide = text_wide(rp, row->label);
    if (wide > table->label_wide) table->label_wide = wide;
    return row;
}

static void add_number_row(InfoTable *table, LocaleStringID label, ULONG value)
{
    char text[16];

    snprintf(text, sizeof(text), "%lu", (unsigned long)value);
    add_row(table, get_string(label), text);
}

static void draw_info_row(void *data, struct RastPort *port, LONG row, LONG left,
                          LONG top, LONG right, LONG bottom, int chosen)
{
    const InfoTable *table = data;
    const InfoRow *info = &table->rows[row];
    const LONG tall = bottom - top + 1;
    LONG wide = table->label_wide;

    if (wide > (right - left) / 2) wide = (right - left) / 2;
    draw_text(port, info->label, left, top, tall, wide, chosen ? pen_on_accent : pen_text);
    left += wide + ui_gap(16);
    if (info->control != CACHE_NONE)
        control_paint_check(port, left, top + (tall - CONTROL_CHECK_SIZE) / 2,
                            cache_setting_enabled(info->control));
    else
        draw_text(port, info->value, left, top, tall, right - left, chosen ? pen_on_accent : pen_text);
}

/* ------------------------------------------------------------------ */
/* Lists with columns                                                  */
/* ------------------------------------------------------------------ */

enum { COLUMNS_MOST = 9 };
typedef struct {
    LONG count;
    LocaleStringID titles[COLUMNS_MOST];
    UWORD shares[COLUMNS_MOST];         /* thousandths of the width */
} Columns;

static const Columns software_columns = { 4,
    { MSG_NAME, MSG_LOCATION, MSG_ADDRESS, MSG_VERSION }, { 420, 200, 200, 180 } };
static const Columns memory_columns = { 4,
    { MSG_NAME, MSG_ADDRESS, MSG_SIZE, MSG_SCSI_TYPE }, { 250, 150, 120, 480 } };
static const Columns drive_columns = { 2, { MSG_DRIVE, MSG_VOLUME }, { 400, 600 } };
static const Columns board_columns = { 6,
    { MSG_BOARD_ADDRESS, MSG_BOARD_SIZE, MSG_BOARD_TYPE, MSG_PRODUCT, MSG_MANUFACTURER, MSG_SERIAL_NO },
    { 170, 90, 170, 230, 210, 130 } };
static const Columns scsi_columns = { 9,
    { MSG_SCSI_ID, MSG_SCSI_TYPE, MSG_SCSI_MANUF, MSG_SCSI_MODEL, MSG_SCSI_REV,
      MSG_SCSI_MAXBLOCKS, MSG_SCSI_ANSI, MSG_SCSI_REAL, MSG_SCSI_FORMAT },
    { 50, 100, 130, 210, 80, 140, 90, 100, 100 } };

/* Where each column starts, and after the last where the row ends: every
 * column is wide enough for its title, whatever the language, and the room
 * left over goes by the shares. */
static void place_columns(struct RastPort *port, const Columns *columns, LONG left, LONG right, LONG *starts)
{
    const LONG wide = right - left + 1;
    LONG i, least[COLUMNS_MOST], spare = wide, share = 0;

    for (i = 0; i < columns->count; i++) {
        least[i] = text_wide(port, get_string(columns->titles[i])) + ui_gap(8);
        spare -= least[i];
    }
    for (i = 0; i <= columns->count; i++) {
        starts[i] = left + (spare > 0 ? spare : wide) * share / 1000;
        if (i < columns->count) share += columns->shares[i];
    }
    if (spare > 0)
        for (i = 1, share = 0; i <= columns->count; i++) {
            share += least[i - 1];
            starts[i] += share;
        }
}

static void draw_cells(struct RastPort *port, const Columns *columns, const char *const *cells,
                       LONG left, LONG top, LONG right, LONG bottom, ULONG pen)
{
    LONG i, starts[COLUMNS_MOST + 1];

    place_columns(port, columns, left, right, starts);
    for (i = 0; i < columns->count; i++)
        draw_text(port, cells[i], starts[i], top, bottom - top + 1,
                  starts[i + 1] - starts[i] - ui_gap(6), pen);
}

/* The titles over a list, in the same places as its cells. */
static void draw_heading(struct RastPort *port, const Columns *columns, const struct CoreList *list)
{
    const char *titles[COLUMNS_MOST];
    const LONG top = list->top - HEAD_TALL, bottom = list->top - 2;
    LONG i;

    for (i = 0; i < columns->count; i++) titles[i] = get_string(columns->titles[i]);
    draw_fill(port, list->left, top, list->right, bottom, pen_back);
    draw_cells(port, columns, titles, list->left + 4, top, list->right - LIST_BAR_WIDE - 4, bottom, pen_text);
    draw_rule(port, list->left, list->top - 1, list->right, list->top - 1, pen_line);
}

static void draw_software_row(void *data, struct RastPort *port, LONG row, LONG left,
                              LONG top, LONG right, LONG bottom, int chosen)
{
    const SoftwareEntry *entry = &((const SoftwareList *)data)->entries[row];
    char address[12], version[16];
    const char *cells[4];

    snprintf(address, sizeof(address), "$%08lX", (unsigned long)entry->address);
    snprintf(version, sizeof(version), "V%u.%u", entry->version, entry->revision);
    cells[0] = entry->name;
    cells[1] = get_location_string(entry->location);
    cells[2] = address;
    cells[3] = version;
    draw_cells(port, &software_columns, cells, left, top, right, bottom, chosen ? pen_on_accent : pen_text);
}

/* The MMU scan is a list of finished lines. */
static void draw_mmu_row(void *data, struct RastPort *port, LONG row, LONG left,
                         LONG top, LONG right, LONG bottom, int chosen)
{
    draw_text(port, ((const SoftwareList *)data)->entries[row].name, left, top, bottom - top + 1,
              right - left, chosen ? pen_on_accent : pen_text);
}

static void draw_memory_row(void *data, struct RastPort *port, LONG row, LONG left,
                            LONG top, LONG right, LONG bottom, int chosen)
{
    const MemoryRegion *region = &memory_regions.regions[row];
    char start[12], size[16];
    const char *cells[4];

    (void)data;
    snprintf(start, sizeof(start), "$%08lX", (unsigned long)region->start_address);
    format_size(region->total_size, size, sizeof(size));
    cells[0] = region->node_name;
    cells[1] = start;
    cells[2] = size;
    cells[3] = region->type_string;
    draw_cells(port, &memory_columns, cells, left, top, right, bottom, chosen ? pen_on_accent : pen_text);
}

static void draw_drive_row(void *data, struct RastPort *port, LONG row, LONG left,
                           LONG top, LONG right, LONG bottom, int chosen)
{
    const char *cells[2] = { drive_list.drives[row].device_name, drive_list.drives[row].volume_name };

    (void)data;
    draw_cells(port, &drive_columns, cells, left, top, right, bottom, chosen ? pen_on_accent : pen_text);
}

static void draw_board_row(void *data, struct RastPort *port, LONG row, LONG left,
                           LONG top, LONG right, LONG bottom, int chosen)
{
    const BoardInfo *board = &board_list.boards[row];
    char product[64], manufacturer[64], serial[32];
    const char *cells[6];

    (void)data;
    cells[0] = board->address_string;
    cells[1] = board->size_string;
    cells[2] = get_board_type_string(board->board_type);
    cells[3] = format_board_field(board, app->board_display, BOARD_FIELD_PRODUCT, product, sizeof(product));
    cells[4] = format_board_field(board, app->board_display, BOARD_FIELD_MANUFACTURER,
                                  manufacturer, sizeof(manufacturer));
    cells[5] = format_board_field(board, app->board_display, BOARD_FIELD_SERIAL, serial, sizeof(serial));
    draw_cells(port, &board_columns, cells, left, top, right, bottom, chosen ? pen_on_accent : pen_text);
}

/* The devices the last scan found, without the empty places of its list. */
static LONG scsi_count;
static UBYTE scsi_rows[MAX_SCSI_DEVICES];

static void draw_scsi_row(void *data, struct RastPort *port, LONG row, LONG left,
                          LONG top, LONG right, LONG bottom, int chosen)
{
    const ScsiDeviceInfo *device = &scsi_device_list.devices[scsi_rows[row]];
    char id[8], blocks[12], real[16], formatted[16];
    const char *cells[9];

    (void)data;
    snprintf(id, sizeof(id), "%d", device->target_id);
    snprintf(blocks, sizeof(blocks), "%lu", (unsigned long)device->max_blocks);
    format_size_mb(device->real_size_mb, real, sizeof(real));
    format_size_mb(device->format_size_mb, formatted, sizeof(formatted));
    cells[0] = id;
    cells[1] = get_scsi_type_string(device->device_type);
    cells[2] = device->manufacturer;
    cells[3] = device->model;
    cells[4] = device->revision;
    cells[5] = blocks;
    cells[6] = get_scsi_ansi_string(device->ansi_version);
    cells[7] = real;
    cells[8] = formatted;
    draw_cells(port, &scsi_columns, cells, left, top, right, bottom, chosen ? pen_on_accent : pen_text);
}

static struct CoreList info_list, software_view, memory_view, memory_details,
                       drive_view, drive_details, board_view;

/* ------------------------------------------------------------------ */
/* Filling the tables                                                  */
/* ------------------------------------------------------------------ */

static void add_hardware_row(const HardwareInfoRow *row, void *data)
{
    InfoTable *table = data;
    InfoRow *added;

    if (table->count && row->group != table->group) add_row(table, "", "");
    table->group = row->group;
    added = add_row(table, row->label, row->value);
    if (added) added->control = row->control;
}

static void fill_hardware(void)
{
    clear_table(&hardware_table);
    visit_hardware_rows((HardwareType)hardware_tabs.active, add_hardware_row, &hardware_table);
    if (!hardware_table.count) add_row(&hardware_table, get_string(MSG_NA), "");
}

static void fill_overview(void)
{
    char buffer[80];
    ULONG i;

    clear_table(&overview_table);
    for (i = 0; i < software_overview_count(); i++)
        add_row(&overview_table, get_string(software_overview_label(i)),
                format_software_overview_value(i, buffer, sizeof(buffer)));
}

static void fill_memory(void)
{
    static const LocaleStringID labels[MEM_COUNT] = {
        MSG_START_ADDRESS, MSG_END_ADDRESS, MSG_TOTAL_SIZE, MSG_MEMORY_TYPE,
        MSG_PRIORITY, MSG_LOWER_BOUND, MSG_UPPER_BOUND, MSG_FIRST_ADDRESS,
        MSG_AMOUNT_FREE, MSG_LARGEST_BLOCK, MSG_NUM_CHUNKS, MSG_NODE_NAME,
        MSG_MEMORY_SPEED
    };
    const LONG index = memory_view.chosen;
    char buffer[64];
    LONG i;

    clear_table(&memory_table);
    if (index < 0) return;
    refresh_memory_region(index);
    for (i = 0; i < MEM_COUNT; i++)
        add_row(&memory_table, get_string(labels[i]),
                format_memory_field(&memory_regions.regions[index], (MemoryField)i, buffer, sizeof(buffer)));
}

static void fill_drive(void)
{
    const char *dash = get_string(MSG_DASH_PLACEHOLDER);
    const DriveInfo *drive;
    InfoTable *t = &drive_table;
    char buffer[64];
    BOOL empty;

    clear_table(t);
    if (drive_view.chosen < 0) return;
    drive = &drive_list.drives[drive_view.chosen];
    empty = drive->disk_state == DISK_NO_DISK;

    add_number_row(t, MSG_DISK_ERRORS, drive->disk_errors);
    add_number_row(t, MSG_UNIT_NUMBER, drive->unit_number);
    add_row(t, get_string(MSG_DISK_STATE), empty ? dash : get_disk_state_string(drive->disk_state));
    add_number_row(t, MSG_TOTAL_BLOCKS, drive->total_blocks);
    if (empty) {
        add_row(t, get_string(MSG_BLOCKS_USED), dash);
        add_row(t, get_string(MSG_BYTES_PER_BLOCK), dash);
        add_row(t, get_string(MSG_DISK_TYPE), get_string(MSG_DISK_NO_DISK_INSERTED));
    } else {
        add_number_row(t, MSG_BLOCKS_USED, drive->blocks_used);
        format_block_size_display(drive, buffer, sizeof(buffer));
        add_row(t, get_string(MSG_BYTES_PER_BLOCK), buffer);
        format_filesystem_display(drive, buffer, sizeof(buffer));
        add_row(t, get_string(MSG_DISK_TYPE), buffer);
    }
    add_row(t, get_string(MSG_VOLUME_NAME), empty || !drive->volume_name[0] ? dash : drive->volume_name);
    add_row(t, get_string(MSG_DEVICE_NAME), drive->handler_name[0] ? drive->handler_name : dash);
    add_number_row(t, MSG_SURFACES, drive->surfaces);
    add_number_row(t, MSG_SECTORS_PER_SIDE, drive->sectors_per_track);
    add_number_row(t, MSG_RESERVED_BLOCKS, drive->reserved_blocks);
    add_number_row(t, MSG_LOWEST_CYLINDER, drive->low_cylinder);
    add_number_row(t, MSG_HIGHEST_CYLINDER, drive->high_cylinder);
    add_number_row(t, MSG_NUM_BUFFERS, drive->num_buffers);
    format_drive_speed(drive, buffer, sizeof(buffer));
    add_row(t, get_string(MSG_SPEED), buffer);
}

static void fill_board(void)
{
    const BoardInfo *board;
    char buffer[64];
    ULONG i, count;

    clear_table(&board_table);
    if (board_view.chosen < 0) return;
    board = &board_list.boards[board_view.chosen];
    count = board_detail_count(board);
    for (i = 0; i < count; i++)
        add_row(&board_table, get_string(board_field_label((BoardField)i, board->board_type)),
                format_board_field(board, app->board_display, (BoardField)i, buffer, sizeof(buffer)));
}

/* ------------------------------------------------------------------ */
/* Buttons                                                             */
/* ------------------------------------------------------------------ */

enum { BUTTONS_MOST = 4 };
typedef struct { LONG action, left, top, wide; const char *label; } Button;
static Button buttons_here[BUTTONS_MOST];
static LONG button_count;

static int action_usable(LONG action)
{
    const DriveInfo *drive = page == PAGE_DRIVES && drive_view.chosen >= 0 ?
                             &drive_list.drives[drive_view.chosen] : NULL;

    switch (action) {
    case A_MEASURE:
        if (page == PAGE_MEMORY) return memory_view.chosen >= 0;
        /* A speed needs a disk and an exec device behind the drive. */
        return drive && drive->handler_name[0] && drive_has_media_evidence(drive);
    case A_SCSI:    return drive && drive->scsi_supported;
    case A_DETAILS: return page == PAGE_BOARDS && board_view.chosen >= 0;
    default:        return 1;
    }
}

/* Returns where the next button goes. */
static LONG place_button(LONG action, const char *label, LONG left, LONG top)
{
    Button *button = &buttons_here[button_count++];

    button->action = action;
    button->label = label;
    button->left = left;
    button->top = top;
    button->wide = tool_wide(rp, label, BUTTON_PAD);
    return left + button->wide + GAP;
}

static void draw_buttons(void)
{
    LONG i;

    for (i = 0; i < button_count; i++) {
        const Button *button = &buttons_here[i];

        tool_button(rp, button->label, button->left, button->top, button->wide, BUTTON_TALL, BUTTON_PAD,
                    !action_usable(button->action) ? TOOL_OFF :
                    button->action == A_BENCHMARKS ? TOOL_STRONG : TOOL_PLAIN);
    }
}

static const Button *button_at(LONG x, LONG y)
{
    LONG i;

    for (i = 0; i < button_count; i++) {
        const Button *button = &buttons_here[i];

        if (x >= button->left && x < button->left + button->wide &&
            y >= button->top && y < button->top + BUTTON_TALL)
            return button;
    }
    return NULL;
}

/* ------------------------------------------------------------------ */
/* Places                                                              */
/* ------------------------------------------------------------------ */

static LONG in_left, in_top, in_right, in_bottom;   /* the window's inside */
static LONG body_top, body_bottom;                  /* between the tabs and the status line */
static char scale_names[2][24], board_names[BOARD_DISPLAY_COUNT][24];
static const char *scale_options[2] = { scale_names[0], scale_names[1] };
static const char *board_options[BOARD_DISPLAY_COUNT] = { board_names[0], board_names[1], board_names[2] };
static struct CoreChoice scale_choice = { 0, 0, 0, 0, scale_options, 2, 0, 0 };
static struct CoreChoice board_choice = { 0, 0, 0, 0, board_options, BOARD_DISPLAY_COUNT, 0, 0 };

static void place_choice(struct CoreChoice *choice, LONG right, LONG top)
{
    LONG i, wide = 0;

    for (i = 0; i < choice->count; i++) {
        const LONG w = text_wide(rp, choice->options[i]);

        if (w > wide) wide = w;
    }
    choice->right = right;
    choice->left = right - wide - ui_gap(16) - 24;
    choice->top = top;
    choice->bottom = top + BUTTON_TALL - 1;
}

static SoftwareList *software_shown(void)
{
    return get_software_list((SoftwareType)software_tabs.active);
}

static void lay_out(void)
{
    const LONG left = window->BorderLeft + PAD;
    LONG right, tools, x;

    in_left = window->BorderLeft;
    in_top = window->BorderTop + MENUBAR_TALL;
    in_right = window->Width - window->BorderRight - 1;
    in_bottom = window->Height - window->BorderBottom - 1;
    right = in_right - PAD;
    body_bottom = in_bottom - STATUS_TALL;
    tools = body_bottom - TOOL_TALL + (TOOL_TALL - BUTTON_TALL) / 2 + 1;

    place_tabs(&pages, left, in_top, right, TAB_TALL);
    body_top = in_top + TAB_TALL;
    button_count = 0;
    x = tool_wide(rp, get_string(MSG_REPORT_OPEN), BUTTON_PAD);
    place_button(A_REPORT, get_string(MSG_REPORT_OPEN), right - x + 1,
                 body_bottom + 1 + (STATUS_TALL - BUTTON_TALL) / 2);

    switch (page) {
    case PAGE_SOFTWARE:
        place_tabs(&software_tabs, left, body_top, right, SUB_TALL);
        body_top += SUB_TALL;
        if (software_tabs.active == SOFTWARE_OVERVIEW) {
            listview_place(&info_list, left, body_top + GAP, right, body_bottom - GAP);
        } else if (software_tabs.active == SOFTWARE_MMU) {
            listview_place(&software_view, left, body_top + GAP, right, body_bottom - GAP);
        } else {
            listview_place(&software_view, left, body_top + HEAD_TALL, right, body_bottom - GAP);
        }
        break;
    case PAGE_HARDWARE:
        place_tabs(&hardware_tabs, left, body_top, right, SUB_TALL);
        body_top += SUB_TALL;
        listview_place(&info_list, left, body_top + GAP, right, body_bottom - GAP);
        break;
    case PAGE_SPEED:
        place_button(A_BENCHMARKS, get_string(MSG_RUN_BENCHMARKS), left, tools);
        place_choice(&scale_choice, right, tools);
        break;
    case PAGE_MEMORY: {
        const LONG top = body_top + HEAD_TALL, row = rp->Font->tf_YSize + 4;
        LONG tall = (memory_regions.count + 1) * row;
        const LONG most = (body_bottom - TOOL_TALL - top) * 2 / 5;

        if (tall > most) tall = most;
        if (tall < row) tall = row;
        listview_place(&memory_view, left, top, right, top + tall - 1);
        listview_place(&memory_details, left, top + tall + GAP, right, body_bottom - TOOL_TALL);
        place_button(A_MEASURE, get_string(MSG_MEASURE_SPEED), left, tools);
        break;
    }
    case PAGE_DRIVES: {
        const LONG split = left + (right - left) / 3;

        listview_place(&drive_view, left, body_top + HEAD_TALL, split, body_bottom - GAP);
        listview_place(&drive_details, split + 2 * GAP, body_top + GAP, right, body_bottom - TOOL_TALL);
        x = place_button(A_MEASURE, get_string(MSG_MEASURE_SPEED), split + 2 * GAP, tools);
        place_button(A_SCSI, get_string(MSG_SCSI_DEVICES), x, tools);
        break;
    }
    case PAGE_BOARDS:
        listview_place(&board_view, left, body_top + HEAD_TALL, right, body_bottom - TOOL_TALL);
        place_button(A_DETAILS, get_string(MSG_BOARD_DETAILS), left, tools);
        place_choice(&board_choice, right, tools);
        break;
    }
}

/* ------------------------------------------------------------------ */
/* Drawing                                                             */
/* ------------------------------------------------------------------ */

static void draw_status(void)
{
    const LONG right = buttons_here[0].left - GAP;

    draw_rule(rp, in_left, body_bottom + 1, in_right, body_bottom + 1, pen_line);
    draw_fill(rp, in_left, body_bottom + 2, right, in_bottom, pen_back);
    draw_text(rp, status_line, in_left + PAD, body_bottom + 2, STATUS_TALL - 2, right - in_left - PAD, pen_dim);
}

static void say(const char *what)
{
    copy_string(status_line, what, sizeof(status_line));
    if (window) draw_status();
}

static void format_mb(ULONG bytes, char *buffer, ULONG size)
{
    char number[16];

    if (!bytes) {
        copy_string(buffer, get_string(MSG_NA), size);
        return;
    }
    format_scaled(number, sizeof(number), bytes / 10000, TRUE);
    snprintf(buffer, size, "%s %s", number, get_string(MSG_MEM_SPEED_UNIT));
}

/* The comparison bars: this Amiga, in the warning colour, then the others. */
static void draw_speed_bars(LONG top, LONG row_tall)
{
    const ULONG most = speed_scale_max(app->bar_scale);
    const LONG left = in_left + PAD, right = in_right - PAD;
    const LONG number_wide = text_wide(rp, "00000000 +"), factor_wide = text_wide(rp, "00000.00");
    const LONG number_left = right - number_wide;
    const ULONG warning = theme_warning();
    const ULONG you = warning == pen_back || warning == pen_accent ? pen_text : warning;
    LONG i, label_wide = text_wide(rp, get_string(MSG_REF_YOU)), bar_left, bar_wide;
    char label[24], text[24];

    for (i = 0; i < NUM_REFERENCE_SYSTEMS; i++) {
        LONG wide;

        format_reference_label(label, sizeof(label), &reference_systems[i], FALSE);
        wide = text_wide(rp, label);
        if (wide > label_wide) label_wide = wide;
    }
    bar_left = left + label_wide + factor_wide + 2 * ui_gap(12);
    bar_wide = number_left - ui_gap(8) - bar_left;

    for (i = 0; i <= NUM_REFERENCE_SYSTEMS; i++) {
        const ReferenceSystem *reference = i ? &reference_systems[i - 1] : NULL;
        const LONG y = top + i * row_tall, inset = row_tall > 20 ? 4 : 1;
        ULONG value, share;
        BOOL over;

        if (reference) {
            format_reference_label(label, sizeof(label), reference, FALSE);
            value = reference->dhrystones;
        } else {
            copy_string(label, get_string(MSG_REF_YOU), sizeof(label));
            value = bench_results.benchmarks_valid ? bench_results.dhrystones : 0;
        }
        draw_text(rp, label, left, y, row_tall, label_wide, pen_text);

        if (reference && bench_results.benchmarks_valid && value) {
            const ULONG factor = bench_results.dhrystones * 100 / value;

            format_scaled(text, sizeof(text), factor, factor >= 100000);
            draw_text(rp, text, left + label_wide + ui_gap(12), y, row_tall, factor_wide, pen_text);
        }

        share = scale_speed_value(value, most, 1000, app->bar_scale);
        over = share > 1000 || value > most;
        if (share > 1000) share = 1000;
        if (bar_wide > 8) {
            const LONG filled = (bar_wide - 2) * (LONG)share / 1000;

            draw_frame(rp, bar_left, y + inset, bar_left + bar_wide - 1, y + row_tall - 1 - inset, pen_line);
            if (filled > 0)
                draw_fill(rp, bar_left + 1, y + inset + 1, bar_left + filled, y + row_tall - 2 - inset,
                          reference ? pen_accent : you);
        }
        if (value) {
            snprintf(text, sizeof(text), "%lu%s", (unsigned long)value, over ? " +" : "");
            draw_text(rp, text, number_left, y, row_tall, number_wide, pen_text);
        }
    }
}

static void draw_speed_results(LONG top, LONG row_tall)
{
    const LONG left = in_left + PAD, wide = in_right - PAD - left;
    char names[64], *name = names, text[6][24];
    const char *labels[6];
    LONG i;

    labels[0] = get_string(MSG_DHRYSTONES);
    labels[1] = get_string(MSG_MIPS);
    labels[2] = get_string(MSG_MFLOPS);
    /* The catalogs keep the three memory headings in one string. */
    copy_string(names, get_string(MSG_MEM_SPEED_HEADER), sizeof(names));
    for (i = 3; i < 6; i++) {
        name += strspn(name, " ");
        labels[i] = name;
        name += strcspn(name, " ");
        if (*name) *name++ = 0;
    }
    for (i = 0; i < 3; i++) copy_string(text[i], get_string(MSG_NA), sizeof(text[i]));
    if (bench_results.benchmarks_valid) {
        snprintf(text[0], sizeof(text[0]), "%lu", (unsigned long)bench_results.dhrystones);
        format_scaled(text[1], sizeof(text[1]), bench_results.mips, TRUE);
        if (hw_info.fpu_type != FPU_NONE && hw_info.fpu_enabled)
            format_scaled(text[2], sizeof(text[2]), bench_results.mflops, TRUE);
    }
    format_mb(bench_results.chip_speed, text[3], sizeof(text[3]));
    format_mb(bench_results.fast_speed, text[4], sizeof(text[4]));
    format_mb(bench_results.rom_speed, text[5], sizeof(text[5]));

    for (i = 0; i < 6; i++) {
        const LONG x = left + wide * (i % 3) / 3, y = top + (i / 3) * row_tall;
        const LONG upper = text_wide(rp, labels[i % 3]), lower = text_wide(rp, labels[i % 3 + 3]);
        const LONG half = (upper > lower ? upper : lower) + ui_gap(12);

        draw_text(rp, labels[i], x, y, row_tall, half - 4, pen_text);
        draw_text(rp, text[i], x + half, y, row_tall, wide / 3 - half - 4, pen_text);
    }
}

static void draw_speed(void)
{
    const LONG room = body_bottom - TOOL_TALL - body_top - 2 * GAP;
    LONG tall = room / (NUM_REFERENCE_SYSTEMS + 1 + 2);
    const LONG most = ui_tall(28), top = body_top + GAP;

    if (tall > most) tall = most;
    draw_speed_bars(top, tall);
    draw_speed_results(top + (NUM_REFERENCE_SYSTEMS + 1) * tall + GAP, tall);
    choice_draw(rp, &scale_choice, 0);
}

static void show_table(struct CoreList *list, InfoTable *table)
{
    list->draw = draw_info_row;
    list->data = table;
    listview_set_count(list, table->count);
    listview_draw(list, window);
}

static void draw_page(void)
{
    draw_fill(rp, in_left, body_top, in_right, body_bottom, pen_back);
    switch (page) {
    case PAGE_SOFTWARE:
        draw_tabs(&software_tabs, in_left, in_right, 0);
        if (software_tabs.active == SOFTWARE_OVERVIEW) {
            show_table(&info_list, &overview_table);
        } else {
            if (software_tabs.active != SOFTWARE_MMU) draw_heading(rp, &software_columns, &software_view);
            listview_draw(&software_view, window);
        }
        break;
    case PAGE_HARDWARE:
        draw_tabs(&hardware_tabs, in_left, in_right, 0);
        show_table(&info_list, &hardware_table);
        break;
    case PAGE_SPEED:
        draw_speed();
        break;
    case PAGE_MEMORY:
        draw_heading(rp, &memory_columns, &memory_view);
        listview_draw(&memory_view, window);
        show_table(&memory_details, &memory_table);
        break;
    case PAGE_DRIVES:
        draw_heading(rp, &drive_columns, &drive_view);
        listview_draw(&drive_view, window);
        show_table(&drive_details, &drive_table);
        break;
    case PAGE_BOARDS:
        draw_heading(rp, &board_columns, &board_view);
        listview_draw(&board_view, window);
        if (!board_list.count)
            draw_text(rp, get_string(MSG_BOARDS_NO_BOARDS_FOUND), board_view.left + 4, board_view.top,
                      HEAD_TALL, board_view.right - board_view.left - 8, pen_dim);
        choice_draw(rp, &board_choice, 0);
        break;
    }
    draw_buttons();
}

static void draw_all(void)
{
    menubar_draw(window);
    draw_tabs(&pages, in_left, in_right, 1);
    draw_page();
    draw_status();
}

static void enable_menus(void)
{
    menubar_enable(window, A_MEASURE, action_usable(A_MEASURE));
    menubar_enable(window, A_SCSI, action_usable(A_SCSI));
    menubar_enable(window, A_DETAILS, action_usable(A_DETAILS));
}

/* The page as the engine has it now. */
static void refresh_page(void)
{
    switch (page) {
    case PAGE_SOFTWARE:
        if (software_tabs.active == SOFTWARE_OVERVIEW) {
            fill_overview();
        } else {
            SoftwareList *list = software_shown();

            software_view.data = list;
            software_view.draw = software_tabs.active == SOFTWARE_MMU ? draw_mmu_row : draw_software_row;
            software_view.font = software_tabs.active == SOFTWARE_MMU ? fixed_font : NULL;
            listview_set_count(&software_view, list ? list->count : 0);
        }
        break;
    case PAGE_HARDWARE: fill_hardware(); break;
    case PAGE_MEMORY:   fill_memory(); break;
    case PAGE_DRIVES:   fill_drive(); break;
    }
}

static void show_page(LONG which)
{
    if (which < 0 || which >= PAGES) return;
    page = which;
    pages.active = which;
    button_forget(rp);
    info_list.first = 0;
    info_list.chosen = -1;
    refresh_page();
    /* Boxes to tick need the height of their sign. */
    info_list.row_tall = page == PAGE_HARDWARE && hardware_tabs.active == HARDWARE_CPU &&
                         rp->Font->tf_YSize + 4 < CONTROL_CHECK_SIZE + 2 ? CONTROL_CHECK_SIZE + 2 : 0;
    lay_out();
    enable_menus();
    draw_all();
}

/* The tabs under the page's own, if it has any. */
static Tabs *sub_tabs(void)
{
    return page == PAGE_SOFTWARE ? &software_tabs : page == PAGE_HARDWARE ? &hardware_tabs : NULL;
}

static void show_sub_page(LONG which)
{
    Tabs *tabs = sub_tabs();

    if (!tabs || which < 0 || which >= tabs->count) return;
    tabs->active = which;
    software_view.first = 0;
    software_view.chosen = -1;
    show_page(page);
}

/* ------------------------------------------------------------------ */
/* The windows beside the main one                                     */
/* ------------------------------------------------------------------ */

enum { PANEL_REPORT, PANEL_SCSI, PANEL_BOARD, PANELS };
typedef struct {
    struct Window *window;
    struct CoreList list;
    char title[96];
} Panel;

static Panel panels[PANELS];
static ReportText report;
static ReportFormat report_format = REPORT_BRIEF;
static const char *report_options[REPORT_COUNT];
static struct CoreChoice report_choice = { 0, 0, 0, 0, report_options, REPORT_COUNT, REPORT_BRIEF, 0 };
static struct ScrollBar report_bar;
static char report_note[MAX_FILENAME_LEN + 64], report_path[MAX_FILENAME_LEN];
static LONG save_left, save_top, save_wide;

static void draw_report_row(void *data, struct RastPort *port, LONG row, LONG left,
                            LONG top, LONG right, LONG bottom, int chosen)
{
    const char *line = report.lines[row];

    (void)data;
    if (strlen(line) > report_bar.first)
        draw_text(port, line + report_bar.first, left, top, bottom - top + 1, right - left,
                  chosen ? pen_on_accent : pen_text);
}

static void lay_out_panel(LONG which)
{
    Panel *panel = &panels[which];
    struct Window *w = panel->window;
    const LONG left = w->BorderLeft + PAD, right = w->Width - w->BorderRight - 1 - PAD;
    LONG top = w->BorderTop + GAP, bottom = w->Height - w->BorderBottom - 1 - GAP;

    if (which == PANEL_REPORT) {
        const char *save = get_string(MSG_REPORT_SAVE_AS);
        LONG columns;

        save_wide = tool_wide(w->RPort, save, BUTTON_PAD);
        save_left = right - save_wide + 1;
        save_top = top;
        report_choice.left = left;
        report_choice.right = left + ui_wide(150);
        report_choice.top = top;
        report_choice.bottom = top + BUTTON_TALL - 1;
        top += BUTTON_TALL + GAP;
        report_bar.left = left;
        report_bar.right = right;
        report_bar.bottom = bottom;
        report_bar.top = bottom - LIST_BAR_WIDE + 1;
        bottom = report_bar.top - GAP;
        columns = (right - left - LIST_BAR_WIDE - 8) / fixed_font->tf_XSize;
        report_bar.total = report.width;
        report_bar.shown = columns > 0 ? columns : 1;
        if (report_bar.total <= report_bar.shown) report_bar.first = 0;
        else if (report_bar.first > report_bar.total - report_bar.shown)
            report_bar.first = report_bar.total - report_bar.shown;
    } else if (which == PANEL_SCSI) {
        top += HEAD_TALL;
    }
    listview_place(&panel->list, left, top, right, bottom);
}

static void draw_panel(LONG which)
{
    Panel *panel = &panels[which];
    struct Window *w = panel->window;
    struct RastPort *port = w->RPort;

    draw_fill(port, w->BorderLeft, w->BorderTop, w->Width - w->BorderRight - 1,
              w->Height - w->BorderBottom - 1, pen_back);
    if (which == PANEL_REPORT) {
        choice_draw(port, &report_choice, 0);
        draw_text(port, report_note, report_choice.right + PAD, save_top, BUTTON_TALL,
                  save_left - report_choice.right - 2 * PAD, pen_dim);
        tool_button(port, get_string(MSG_REPORT_SAVE_AS), save_left, save_top, save_wide, BUTTON_TALL,
                    BUTTON_PAD, TOOL_PLAIN);
        scrollbar_draw(port, &report_bar);
    } else if (which == PANEL_SCSI) {
        draw_heading(port, &scsi_columns, &panel->list);
        if (!scsi_count)
            draw_text(port, get_string(MSG_SCSI_NO_DEVICES), panel->list.left + 4, panel->list.top,
                      HEAD_TALL, panel->list.right - panel->list.left - 8, pen_dim);
    }
    if (which != PANEL_SCSI || scsi_count) listview_draw(&panel->list, w);
}

static void draw_report_panel(void) { draw_panel(PANEL_REPORT); }
static void draw_scsi_panel(void) { draw_panel(PANEL_SCSI); }
static void draw_board_panel(void) { draw_panel(PANEL_BOARD); }
static void (*const panel_draws[PANELS])(void) = { draw_report_panel, draw_scsi_panel, draw_board_panel };

static void close_panel(LONG which)
{
    Panel *panel = &panels[which];

    if (!panel->window) return;
    button_forget(panel->window->RPort);
    window_keep_drawn(panel->window, XSYSINFO_NAME, NULL);
    listview_end(&panel->list);
    CloseWindow(panel->window);
    panel->window = NULL;
    if (which == PANEL_REPORT) free_report(&report);
}

/* The window opened, or brought forward when it is there already. */
static int open_panel(LONG which, const char *title, LONG wide, LONG tall)
{
    Panel *panel = &panels[which];
    struct Screen *screen = window->WScreen;
    const LONG top = screen_room_top(screen), bottom = screen_room_bottom(screen);

    copy_string(panel->title, title, sizeof(panel->title));
    if (panel->window) {
        SetWindowTitles(panel->window, (CONST_STRPTR)panel->title, (CONST_STRPTR)~0);
        window_show_front(panel->window);
        return 1;
    }
    if (wide > screen->Width) wide = screen->Width;
    if (tall > bottom - top) tall = bottom - top;
    panel->window = OpenWindowTags(NULL,
        WA_Left, (screen->Width - wide) / 2, WA_Top, top + (bottom - top - tall) / 2,
        WA_Width, wide, WA_Height, tall, WA_Title, (ULONG)panel->title,
        WA_DragBar, TRUE, WA_DepthGadget, TRUE, WA_CloseGadget, TRUE,
        WA_SizeGadget, TRUE, WA_SizeBBottom, TRUE,
        WA_MinWidth, wide < 320 ? wide : 320, WA_MinHeight, tall < 120 ? tall : 120,
        WA_MaxWidth, -1, WA_MaxHeight, -1, WA_Activate, TRUE,
        WA_ReportMouse, TRUE, window_refresh_tag(), TRUE, WA_PubScreen, (ULONG)screen,
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_NEWSIZE | IDCMP_REFRESHWINDOW | IDCMP_MOUSEBUTTONS |
            IDCMP_MOUSEMOVE | IDCMP_RAWKEY | IDCMP_VANILLAKEY, TAG_DONE);
    if (!panel->window) return 0;
    SetFont(panel->window->RPort, rp->Font);
    SetDrMd(panel->window->RPort, JAM1);
    listview_begin(&panel->list);
    window_keep_drawn(panel->window, XSYSINFO_NAME, panel_draws[which]);
    return 1;
}

static void set_busy(int busy)
{
    LONG i;

    if (busy) SetWindowPointer(window, WA_BusyPointer, TRUE, TAG_DONE);
    else SetWindowPointer(window, TAG_DONE);
    for (i = 0; i < PANELS; i++) {
        if (!panels[i].window) continue;
        if (busy) SetWindowPointer(panels[i].window, WA_BusyPointer, TRUE, TAG_DONE);
        else SetWindowPointer(panels[i].window, TAG_DONE);
    }
}

/* ---- The report ---- */

static int make_report(ReportFormat format)
{
    ReportText next;

    memset(&next, 0, sizeof(next));
    if (!create_report(&next, format)) {
        copy_string(report_note, get_string(MSG_REPORT_FAILED), sizeof(report_note));
        say(report_note);
        report_choice.chosen = report_format;
        return 0;
    }
    free_report(&report);
    report = next;
    report_format = format;
    report_choice.chosen = format;
    report_bar.first = 0;
    report_note[0] = 0;
    return 1;
}

static void show_report_text(void)
{
    struct CoreList *list = &panels[PANEL_REPORT].list;

    list->draw = draw_report_row;
    list->font = fixed_font;
    list->first = 0;
    listview_set_count(list, report.count);
    lay_out_panel(PANEL_REPORT);
    draw_panel(PANEL_REPORT);
}

static void open_report(void)
{
    /* Made again each time: values may have been measured since. */
    if (!make_report(report_format)) return;
    if (!open_panel(PANEL_REPORT, get_string(MSG_REPORT_TITLE), 88 * fixed_font->tf_XSize, 480)) {
        free_report(&report);
        say(get_string(MSG_ERR_NO_WINDOW));
        return;
    }
    show_report_text();
}

static int write_report(const char *path, void *data)
{
    (void)data;
    return save_report(&report, path);
}

static void save_shown_report(void)
{
    static const struct SaveAsKind kind = { NULL, NULL, ".txt", "RAM:", "xsysinfo.txt", 0 };
    int done;

    if (!AslBase) {
        copy_string(report_note, get_string(MSG_REPORT_SAVE_FAILED), sizeof(report_note));
        draw_panel(PANEL_REPORT);
        return;
    }
    done = saveas_ask(panels[PANEL_REPORT].window, &kind, report_path, sizeof(report_path), write_report, NULL);
    if (done == SAVEAS_SAVED)
        snprintf(report_note, sizeof(report_note), get_string(MSG_REPORT_SAVED), report_path);
    else if (done == SAVEAS_FAILED)
        copy_string(report_note, get_string(MSG_REPORT_SAVE_FAILED), sizeof(report_note));
    draw_panel(PANEL_REPORT);
}

static void scroll_report(LONG by)
{
    const LONG most = report_bar.total > report_bar.shown ? report_bar.total - report_bar.shown : 0;
    LONG first = (LONG)report_bar.first + by;

    if (first > most) first = most;
    if (first < 0) first = 0;
    if ((ULONG)first == report_bar.first) return;
    report_bar.first = first;
    draw_panel(PANEL_REPORT);
}

/* ---- The other two ---- */

static void show_board_details(void)
{
    fill_board();
    if (!board_table.count) {
        close_panel(PANEL_BOARD);
        return;
    }
    if (!open_panel(PANEL_BOARD, get_string(MSG_BOARD_DETAILS_TITLE), ui_wide(460),
                    (BOARD_FIELD_COUNT + 2) * (rp->Font->tf_YSize + 4) + 2 * GAP + window->BorderTop +
                        window->BorderBottom)) {
        say(get_string(MSG_ERR_NO_WINDOW));
        return;
    }
    panels[PANEL_BOARD].list.draw = draw_info_row;
    panels[PANEL_BOARD].list.data = &board_table;
    listview_set_count(&panels[PANEL_BOARD].list, board_table.count);
    lay_out_panel(PANEL_BOARD);
    draw_panel(PANEL_BOARD);
}

static void show_scsi_devices(void)
{
    const DriveInfo *drive = &drive_list.drives[drive_view.chosen];
    char title[96];
    ULONG i;

    /* The scan frees the devices an open window still shows. */
    close_panel(PANEL_SCSI);
    set_busy(1);
    scan_scsi_devices(drive->handler_name, drive->unit_number);
    set_busy(0);
    scsi_count = 0;
    for (i = 0; i < scsi_device_list.count && scsi_count < MAX_SCSI_DEVICES; i++)
        if (scsi_device_list.devices[i].is_valid) scsi_rows[scsi_count++] = i;

    snprintf(title, sizeof(title), "%s: %s", get_string(MSG_HARDWARE_SCSI), drive->handler_name);
    if (!open_panel(PANEL_SCSI, title, 760, 260)) {
        say(get_string(MSG_ERR_NO_WINDOW));
        return;
    }
    panels[PANEL_SCSI].list.draw = draw_scsi_row;
    listview_set_count(&panels[PANEL_SCSI].list, scsi_count);
    lay_out_panel(PANEL_SCSI);
    draw_panel(PANEL_SCSI);
}

/* ------------------------------------------------------------------ */
/* Measuring                                                           */
/* ------------------------------------------------------------------ */

/* Says so in the middle of the window, where it is seen: during a
 * measurement the whole Amiga stands still. */
static void begin_measuring(void)
{
    const char *text = get_string(MSG_MEASURING_SPEED);
    const LONG wide = text_wide(rp, text) + 4 * PAD, tall = rp->Font->tf_YSize + 4 * GAP;
    const LONG left = (in_left + in_right - wide) / 2, top = (body_top + body_bottom - tall) / 2;

    tooltip_hide();
    say(text);
    draw_raised_box(rp, left, top, left + wide - 1, top + tall - 1, pen_back, pen_accent, pen_back);
    draw_text(rp, text, left + 2 * PAD, top, tall, wide - 2 * PAD, pen_text);
    set_busy(1);
    /* On the screen before Forbid() keeps every other task from running. */
    WaitBlit();
    WaitTOF();
    WaitTOF();
}

static void end_measuring(void)
{
    set_busy(0);
    status_line[0] = 0;
    button_let_go();
    refresh_page();
    enable_menus();
    draw_all();
}

static void run_speed_test(void)
{
    if (page != PAGE_SPEED) show_page(PAGE_SPEED);
    begin_measuring();
    Forbid();
    run_benchmarks();
    Permit();
    end_measuring();
}

static void measure_chosen(void)
{
    begin_measuring();
    if (page == PAGE_MEMORY) {
        Forbid();
        measure_memory_speed(memory_view.chosen);
        Permit();
        publish_memory_speed(memory_view.chosen);
    } else {
        measure_drive_speed(drive_view.chosen);
    }
    end_measuring();
}

/* ------------------------------------------------------------------ */
/* What the user does                                                  */
/* ------------------------------------------------------------------ */

static void show_about(void)
{
    static char text[400];

    snprintf(text, sizeof(text),
             "%s %s\n%s\n\n(C) 2025-2026 Stefan Reinauer\nhttps://github.com/reinauer/xsysinfo\n\n"
             "FamiOS version by the xSysInfo contributors, 2026.\nBSD 2-Clause License.",
             XSYSINFO_NAME, version_text, get_string(MSG_TAGLINE));
    ask_yes(window, "About xSysInfo", text, "OK");
}

/* Returns 0 when the program is to end. */
static int act(LONG action)
{
    tooltip_hide();
    if (!action_usable(action)) return 1;
    if (action >= A_PAGE && action < A_PAGE + PAGES) {
        show_page(action - A_PAGE);
        return 1;
    }
    switch (action) {
    case A_CLOSE:      return app_close();
    case A_QUIT:       return 0;
    case A_ABOUT:      show_about(); break;
    case A_REPORT:     open_report(); break;
    case A_BENCHMARKS: run_speed_test(); break;
    case A_MEASURE:    measure_chosen(); break;
    case A_SCSI:       show_scsi_devices(); break;
    case A_DETAILS:    show_board_details(); break;
    }
    return 1;
}

static void memory_chosen(void)
{
    fill_memory();
    enable_menus();
    show_table(&memory_details, &memory_table);
    draw_buttons();
}

static void drive_chosen(void)
{
    set_busy(1);
    check_disk_present(drive_view.chosen);
    set_busy(0);
    fill_drive();
    enable_menus();
    listview_draw(&drive_view, window);
    show_table(&drive_details, &drive_table);
    draw_buttons();
}

static void board_chosen(void)
{
    enable_menus();
    draw_buttons();
    if (panels[PANEL_BOARD].window) show_board_details();
}

/* A list that is only read: it scrolls, and no row is ever chosen in it. */
static int scroll_click(struct CoreList *list, LONG x, LONG y)
{
    if (x < list->left || x > list->right || y < list->top || y > list->bottom) return 0;
    if (x > list->right - LIST_BAR_WIDE - 2) listview_click(list, window, x, y);
    return 1;
}

static int scroll_key(struct CoreList *list, struct Window *w, UWORD code)
{
    const LONG before = list->first, room = listview_rows_room(list);

    switch (code) {
    case RAW_WHEEL_UP: case RAW_WHEEL_DOWN:
        return listview_key(list, w, code) != LIST_NOTHING;
    case RAW_UP:   list->first--; break;
    case RAW_DOWN: list->first++; break;
    case 0x48:     list->first -= room - 1; break;      /* Page Up */
    case 0x49:     list->first += room - 1; break;      /* Page Down */
    case 0x70:     list->first = 0; break;              /* Home */
    case 0x71:     list->first = list->count; break;    /* End */
    default:       return 0;
    }
    if (list->first > list->count - room) list->first = list->count - room;
    if (list->first < 0) list->first = 0;
    if (list->first != before) listview_draw(list, w);
    return 1;
}

static int has_boxes(void)
{
    return page == PAGE_HARDWARE && hardware_tabs.active == HARDWARE_CPU;
}

static void toggle_cache_row(LONG row)
{
    if (row < 0 || row >= hardware_table.count || hardware_table.rows[row].control == CACHE_NONE) return;
    toggle_cache_setting(hardware_table.rows[row].control);
    refresh_cache_status();
    fill_hardware();
    show_table(&info_list, &hardware_table);
}

static int press(LONG x, LONG y)
{
    Tabs *tabs = sub_tabs();
    const Button *button;
    LONG hit;

    tooltip_hide();
    button = button_at(x, y);
    if (button) {
        button_hold(rp, x, y);
        return act(button->action);
    }
    if ((hit = tab_at(&pages, x, y)) >= 0) {
        show_page(hit);
        return 1;
    }
    if (tabs && (hit = tab_at(tabs, x, y)) >= 0) {
        show_sub_page(hit);
        return 1;
    }
    switch (page) {
    case PAGE_SOFTWARE:
        scroll_click(software_tabs.active == SOFTWARE_OVERVIEW ? &info_list : &software_view, x, y);
        break;
    case PAGE_HARDWARE:
        if (scroll_click(&info_list, x, y) && has_boxes() && x <= info_list.right - LIST_BAR_WIDE - 2)
            toggle_cache_row(info_list.first + (y - info_list.top) /
                             (info_list.row_tall ? info_list.row_tall : rp->Font->tf_YSize + 4));
        break;
    case PAGE_SPEED:
        if (choice_click(&scale_choice, window, x, y)) {
            app->bar_scale = scale_choice.chosen ? SCALE_SHRINK : SCALE_EXPAND;
            draw_page();
        }
        break;
    case PAGE_MEMORY:
        if (!scroll_click(&memory_details, x, y) &&
            listview_click(&memory_view, window, x, y) >= LIST_CHOSEN && !memory_view.dragging)
            memory_chosen();
        break;
    case PAGE_DRIVES: {
        const LONG before = drive_view.chosen;

        if (!scroll_click(&drive_details, x, y)) {
            hit = listview_click(&drive_view, window, x, y);
            /* Looking for a disk may start a motor: once for each choice. */
            if (hit == LIST_CHOSEN || (hit == LIST_DOUBLE && drive_view.chosen != before)) drive_chosen();
        }
        break;
    }
    case PAGE_BOARDS:
        if (choice_click(&board_choice, window, x, y)) {
            app->board_display = (BoardDisplay)board_choice.chosen;
            listview_draw(&board_view, window);
            if (panels[PANEL_BOARD].window) show_board_details();
            break;
        }
        hit = listview_click(&board_view, window, x, y);
        if (hit == LIST_CHOSEN) board_chosen();
        else if (hit == LIST_DOUBLE) show_board_details();
        break;
    }
    return 1;
}

static void raw_key(UWORD code)
{
    Tabs *tabs = sub_tabs();

    if (tabs && (code == RAW_LEFT || code == RAW_RIGHT)) {
        show_sub_page(tabs->active + (code == RAW_RIGHT ? 1 : -1));
        return;
    }
    switch (page) {
    case PAGE_SOFTWARE:
        scroll_key(software_tabs.active == SOFTWARE_OVERVIEW ? &info_list : &software_view, window, code);
        break;
    case PAGE_HARDWARE:
        if (has_boxes()) listview_key(&info_list, window, code);
        else scroll_key(&info_list, window, code);
        break;
    case PAGE_MEMORY:
        if (listview_key(&memory_view, window, code) == LIST_CHOSEN) memory_chosen();
        break;
    case PAGE_DRIVES: {
        const LONG before = drive_view.chosen;

        if (listview_key(&drive_view, window, code) == LIST_CHOSEN && drive_view.chosen != before)
            drive_chosen();
        break;
    }
    case PAGE_BOARDS:
        if (listview_key(&board_view, window, code) == LIST_CHOSEN) board_chosen();
        break;
    }
}

static int typed_key(UWORD code, UWORD qualifier)
{
    const int done = menubar_shortcut(window, code, qualifier, act);

    if (done != MENUBAR_OUTSIDE) return done != MENUBAR_CLOSE;
    if (key_command(qualifier)) return 1;
    if (code >= '1' && code < '1' + PAGES) show_page(code - '1');
    else if (code == '\t') show_page((page + (key_shift(qualifier) ? PAGES - 1 : 1)) % PAGES);
    else if ((code == ' ' || code == '\r') && has_boxes()) toggle_cache_row(info_list.chosen);
    else if (code == '\r' && page == PAGE_BOARDS) act(A_DETAILS);
    return 1;
}

static struct CoreList *const scrolled[] = {
    &info_list, &software_view, &memory_view, &memory_details, &drive_view, &drive_details, &board_view
};
enum { LISTS = sizeof(scrolled) / sizeof(scrolled[0]) };

static const char *tip_at(LONG x, LONG y)
{
    const Button *button = button_at(x, y);

    if (!button) return NULL;
    switch (button->action) {
    case A_REPORT:     return "Shows the whole report, to read or to save (Ctrl+T)";
    case A_BENCHMARKS: return "Measures this Amiga; everything stands still meanwhile (Ctrl+R)";
    case A_MEASURE:    return page == PAGE_MEMORY ? "Measures how fast this memory is read (Ctrl+M)" :
                                                    "Measures how fast this drive is read (Ctrl+M)";
    case A_SCSI:       return "Lists what is connected to this drive's SCSI controller";
    case A_DETAILS:    return "Shows all that is known about this board (Return)";
    default:           return NULL;
    }
}

static int main_messages(void)
{
    struct IntuiMessage *message;
    LONG i;

    while (window && (message = (struct IntuiMessage *)GetMsg(window->UserPort))) {
        const ULONG kind = message->Class;
        const UWORD code = message->Code, qualifier = message->Qualifier;
        const LONG x = message->MouseX, y = message->MouseY;

        ReplyMsg((struct Message *)message);
        switch (kind) {
        case IDCMP_CLOSEWINDOW:
            if (!act(A_CLOSE)) return 0;
            break;
        case IDCMP_NEWSIZE:
            button_forget(rp);
            lay_out();
            draw_all();
            break;
        case IDCMP_REFRESHWINDOW:
            window_refresh(window, XSYSINFO_NAME, draw_all);
            break;
        case IDCMP_MENUPICK:
            if (!menubar_picked(code, act)) return 0;
            break;
        case IDCMP_INTUITICKS:
            tooltip_ticked(window, tip_at);
            break;
        case IDCMP_MOUSEBUTTONS:
            if (code == SELECTDOWN) {
                const int bar = menubar_click(window, x, y, act, draw_all);

                if (bar == MENUBAR_CLOSE) return 0;
                if (bar == MENUBAR_OUTSIDE && !press(x, y)) return 0;
            } else if (code == SELECTUP) {
                for (i = 0; i < LISTS; i++) {
                    if (!scrolled[i]->dragging) continue;
                    listview_release(scrolled[i]);
                    listview_draw(scrolled[i], window);
                }
                button_let_go();
            }
            break;
        case IDCMP_MOUSEMOVE:
            for (i = 0; i < LISTS; i++)
                if (scrolled[i]->dragging) listview_move(scrolled[i], window, y);
            break;
        case IDCMP_RAWKEY:
            if (code & IECODE_UP_PREFIX) break;
            tooltip_hide();
            switch (menubar_key(window, code, qualifier, act, draw_all)) {
            case MENUBAR_CLOSE:   return 0;
            case MENUBAR_OUTSIDE: raw_key(code); break;
            }
            break;
        case IDCMP_VANILLAKEY:
            if (!typed_key(code, qualifier)) return 0;
            break;
        }
    }
    return 1;
}

static void panel_press(LONG which, LONG x, LONG y)
{
    Panel *panel = &panels[which];

    if (which == PANEL_REPORT) {
        if (choice_click(&report_choice, panel->window, x, y)) {
            if (make_report((ReportFormat)report_choice.chosen)) show_report_text();
            else draw_panel(PANEL_REPORT);
            return;
        }
        if (x >= save_left && x < save_left + save_wide && y >= save_top && y < save_top + BUTTON_TALL) {
            button_hold(panel->window->RPort, x, y);
            save_shown_report();
            button_let_go();
            return;
        }
        if (scrollbar_hit(&report_bar, x, y)) {
            if (scrollbar_press(&report_bar, x, y)) draw_panel(PANEL_REPORT);
            return;
        }
    }
    if (x > panel->list.right - LIST_BAR_WIDE - 2) listview_click(&panel->list, panel->window, x, y);
}

/* Returns 0 when the program is to end. */
static int panel_messages(LONG which)
{
    Panel *panel = &panels[which];
    struct IntuiMessage *message;

    while (panel->window && (message = (struct IntuiMessage *)GetMsg(panel->window->UserPort))) {
        const ULONG kind = message->Class;
        const UWORD code = message->Code, qualifier = message->Qualifier;
        const LONG x = message->MouseX, y = message->MouseY;

        ReplyMsg((struct Message *)message);
        switch (kind) {
        case IDCMP_CLOSEWINDOW:
            close_panel(which);
            return 1;
        case IDCMP_NEWSIZE:
            button_forget(panel->window->RPort);
            lay_out_panel(which);
            draw_panel(which);
            break;
        case IDCMP_REFRESHWINDOW:
            window_refresh(panel->window, XSYSINFO_NAME, panel_draws[which]);
            break;
        case IDCMP_MOUSEBUTTONS:
            if (code == SELECTDOWN) {
                panel_press(which, x, y);
            } else if (code == SELECTUP) {
                const int held = panel->list.dragging || report_bar.dragging;

                listview_release(&panel->list);
                scrollbar_release(&report_bar);
                button_let_go();
                if (held) draw_panel(which);
            }
            break;
        case IDCMP_MOUSEMOVE:
            if (panel->list.dragging) listview_move(&panel->list, panel->window, y);
            else if (which == PANEL_REPORT && report_bar.dragging && scrollbar_drag(&report_bar, x, y))
                draw_panel(which);
            break;
        case IDCMP_RAWKEY:
            if (code & IECODE_UP_PREFIX) break;
            if (which == PANEL_REPORT && (code == RAW_LEFT || code == RAW_RIGHT))
                scroll_report(code == RAW_RIGHT ? 8 : -8);
            else
                scroll_key(&panel->list, panel->window, code);
            break;
        case IDCMP_VANILLAKEY: {
            const UWORD key = key_typed(code, qualifier);

            if (key == KEY_CTRL('q')) return 0;
            if (key == KEY_CTRL('w') || code == 27) {
                close_panel(which);
                return 1;
            }
            if (which == PANEL_REPORT && (key == KEY_CTRL('s') || saveas_key(code, qualifier)))
                save_shown_report();
            break;
        }
        }
    }
    return 1;
}

static void run(void)
{
    for (;;) {
        ULONG wait = SIGBREAKF_CTRL_C | app_signal() | 1UL << window->UserPort->mp_SigBit;
        /* The clock ticks only while it is in sight, as in the classic program. */
        const ULONG tick = clock_refresh_signal(page == PAGE_HARDWARE && hardware_tabs.active == HARDWARE_CLOCK);
        ULONG got;
        LONG i;

        for (i = 0; i < PANELS; i++)
            if (panels[i].window) wait |= 1UL << panels[i].window->UserPort->mp_SigBit;
        got = Wait(wait | tick);
        if (got & SIGBREAKF_CTRL_C) return;
        if ((got & app_signal()) && !app_commands(NULL)) return;
        if (!main_messages()) return;
        for (i = 0; i < PANELS; i++)
            if (!panel_messages(i)) return;
        if ((got & tick) && clock_refresh_ready() && page == PAGE_HARDWARE) {
            fill_hardware();
            show_table(&info_list, &hardware_table);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Opening and closing                                                 */
/* ------------------------------------------------------------------ */

static struct NewMenu menus[] = {
    {NM_TITLE, (STRPTR)"File", NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR)"Report...", (STRPTR)"T", 0, 0, (APTR)A_REPORT},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR)"Close", (STRPTR)"W", 0, 0, (APTR)A_CLOSE},
    {NM_ITEM, (STRPTR)"Quit", (STRPTR)"Q", 0, 0, (APTR)A_QUIT},
    {NM_TITLE, (STRPTR)"View", NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR)"Software (1)", NULL, 0, 0, (APTR)(A_PAGE + PAGE_SOFTWARE)},
    {NM_ITEM, (STRPTR)"Hardware (2)", NULL, 0, 0, (APTR)(A_PAGE + PAGE_HARDWARE)},
    {NM_ITEM, (STRPTR)"Speed (3)", NULL, 0, 0, (APTR)(A_PAGE + PAGE_SPEED)},
    {NM_ITEM, (STRPTR)"Memory (4)", NULL, 0, 0, (APTR)(A_PAGE + PAGE_MEMORY)},
    {NM_ITEM, (STRPTR)"Drives (5)", NULL, 0, 0, (APTR)(A_PAGE + PAGE_DRIVES)},
    {NM_ITEM, (STRPTR)"Boards (6)", NULL, 0, 0, (APTR)(A_PAGE + PAGE_BOARDS)},
    {NM_TITLE, (STRPTR)"Measure", NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR)"Run benchmarks", (STRPTR)"R", 0, 0, (APTR)A_BENCHMARKS},
    {NM_ITEM, (STRPTR)"Measure speed", (STRPTR)"M", 0, 0, (APTR)A_MEASURE},
    {NM_ITEM, NM_BARLABEL, NULL, 0, 0, NULL},
    {NM_ITEM, (STRPTR)"SCSI devices...", NULL, 0, 0, (APTR)A_SCSI},
    {NM_ITEM, (STRPTR)"Board details...", NULL, 0, 0, (APTR)A_DETAILS},
    {NM_END, NULL, NULL, 0, 0, NULL}
};

static void name_everything(void)
{
    static const LocaleStringID page_names[PAGES] = {
        MSG_SOFTWARE_TITLE, MSG_HARDWARE_TITLE, MSG_SPEED_TITLE,
        MSG_MEMORY_TITLE, MSG_DRIVES_TITLE, MSG_BOARDS_TITLE
    };
    static const LocaleStringID software_names[SOFTWARE_COUNT] = {
        MSG_SOFTWARE_OVERVIEW, MSG_LIBRARIES, MSG_DEVICES, MSG_RESOURCES, MSG_MMU_ENTRIES
    };
    static const LocaleStringID hardware_names[HARDWARE_COUNT] = {
        MSG_HARDWARE_STD, MSG_HARDWARE_CPU, MSG_CHIPSET_TITLE, MSG_HARDWARE_SCSI, MSG_CLOCK
    };
    static const LocaleStringID display_names[BOARD_DISPLAY_COUNT] = {
        MSG_BOARD_NAMES, MSG_BOARD_DECIMAL, MSG_BOARD_HEX
    };
    LONG i;

    pages.count = PAGES;
    for (i = 0; i < PAGES; i++) pages.titles[i] = get_string(page_names[i]);
    software_tabs.count = SOFTWARE_COUNT;
    title_strip(&software_tabs, software_names, software_titles);
    hardware_tabs.count = HARDWARE_COUNT;
    title_strip(&hardware_tabs, hardware_names, hardware_titles);
    title_case(get_string(MSG_EXPAND), scale_names[0], sizeof(scale_names[0]));
    title_case(get_string(MSG_SHRINK), scale_names[1], sizeof(scale_names[1]));
    for (i = 0; i < BOARD_DISPLAY_COUNT; i++)
        title_case(get_string(display_names[i]), board_names[i], sizeof(board_names[i]));
    for (i = 0; i < REPORT_COUNT; i++) report_options[i] = report_format_name((ReportFormat)i);
}

static int open_window(struct Screen *screen, const struct DrawInfo *info)
{
    static char title[64];
    const LONG top = screen_room_top(screen), room = screen_room_bottom(screen) - top;
    const LONG wide = screen->Width < 720 ? screen->Width : 720, tall = room < 480 ? room : 480;
    LONG i;

    snprintf(title, sizeof(title), "%s %s", XSYSINFO_NAME, XSYSINFO_VERSION);
    window = OpenWindowTags(NULL,
        WA_Left, (screen->Width - wide) / 2, WA_Top, top + (room - tall) / 2,
        WA_Width, wide, WA_Height, tall, WA_Title, (ULONG)title,
        WA_DragBar, TRUE, WA_DepthGadget, TRUE, WA_CloseGadget, TRUE,
        WA_SizeGadget, TRUE, WA_SizeBBottom, TRUE,
        WA_MinWidth, wide < 520 ? wide : 520, WA_MinHeight, tall < 300 ? tall : 300,
        WA_MaxWidth, -1, WA_MaxHeight, -1, WA_Activate, TRUE, WA_NewLookMenus, TRUE,
        WA_ReportMouse, TRUE, window_refresh_tag(), TRUE, WA_PubScreen, (ULONG)screen,
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_NEWSIZE | IDCMP_REFRESHWINDOW | IDCMP_MOUSEBUTTONS |
            IDCMP_MOUSEMOVE | IDCMP_RAWKEY | IDCMP_VANILLAKEY | IDCMP_MENUPICK | IDCMP_INTUITICKS,
        TAG_DONE);
    if (!window) return 0;
    rp = window->RPort;
    SetFont(rp, info->dri_Font);
    line_tall = info->dri_Font->tf_YSize;
    low = room < 300;
    SetDrMd(rp, JAM1);

    for (i = 0; i < LISTS; i++) listview_begin(scrolled[i]);
    memory_view.draw = draw_memory_row;
    listview_set_count(&memory_view, memory_regions.count);
    memory_view.chosen = memory_regions.count ? 0 : -1;
    drive_view.draw = draw_drive_row;
    listview_set_count(&drive_view, drive_list.count);
    /* The first drive is shown as found: no disk is looked for until asked. */
    drive_view.chosen = drive_list.count ? 0 : -1;
    board_view.draw = draw_board_row;
    listview_set_count(&board_view, board_list.count);
    board_view.chosen = board_list.count ? 0 : -1;
    board_choice.off = !board_list.count;

    menubar_offer_screen(screen_choose_mode, 1);
    /* Without Ask Agent, as every FamiOS conversion of this author. */
    menubar_attach(window, menus, XSYSINFO_NAME, -1, A_ABOUT);
    app_window(window);
    window_keep_drawn(window, XSYSINFO_NAME, draw_all);
    return 1;
}

static void close_window(void)
{
    LONG i;

    for (i = 0; i < PANELS; i++) close_panel(i);
    tooltip_hide();
    cleanup_clock_refresh();
    window_keep_drawn(window, XSYSINFO_NAME, NULL);
    app_window(NULL);
    menubar_detach(window);
    for (i = 0; i < LISTS; i++) listview_end(scrolled[i]);
    CloseWindow(window);
    window = NULL;
    rp = NULL;
}

int window_run(const char *version, const char *warning)
{
    int opened = 0;

    version_text = version;
    fixed_font = GfxBase->DefaultFont;
    name_everything();
    if (warning) copy_string(status_line, warning, sizeof(status_line));
    do {
        struct Screen *screen = screen_begin(XSYSINFO_NAME);
        struct DrawInfo *info;

        if (!screen) break;
        info = GetScreenDrawInfo(screen);
        if (info) {
            theme_begin(screen, info);
            /* With four colours the nearest to grey is the background itself:
             * closed tabs and unusable buttons would not be seen. */
            if (pen_dim == pen_back) pen_dim = pen_line != pen_back ? pen_line : pen_text;
            if (open_window(screen, info)) {
                opened = 1;
                splash_close();
                show_page(page);
                run();
                close_window();
            }
            theme_end(screen);
            FreeScreenDrawInfo(screen, info);
        }
        screen_end(screen);
    } while (opened && screen_reopen_wanted());
    return opened;
}
