# xSysInfo for FamiOS

`famios/` builds xSysInfo with a FamiOS window in place of the classic and
MUI interfaces. Detection, measurements, reports and translations are the
files in `../src`, shared with the classic program, which still builds from
the parent folder as before.

## Building

    make FAMIOS_SDK=<SDK folder> FAMIOS_TOOLCHAIN=<toolchain folder> package

The parent folder's `make` must have run first (or `BINDINGS` must name a
folder where it did): it prepares the identify.library and mmu.library
headers, identify.library and the catalogs. See the top of `Makefile`.

## Files

| File | What it is |
| --- | --- |
| `xsysinfo.c` | Start, arguments, tool types, detection with the splash, Shell reports |
| `window.c` | All windows |
| `libc.c`, `libc/` | The few C library and amiga.lib functions the engine needs |
| `dhrystone.s` | Dhrystone as the classic program's compiler makes it (`dhrystone.sh`) |
| `tests/` | `libc.c` checked against the PC's C library |

## Where the MUI interface went

| MUI | FamiOS |
| --- | --- |
| Page list, hardware register | Tabs; 1-6, Tab, left and right |
| Lists | `core_list` |
| Speed gauges | Drawn bars |
| Cache check marks | Boxes on Hardware > CPU; click or Space |
| Cycle gadgets | `core_control` choices |
| Report window | The same, with Save as (Ctrl+S) |
| MMU help bubbles | The legend at the end of the MMU list |
| Menu `P` Report | Ctrl+T, as Ctrl+P is Print in every FamiOS program |
| Ask Agent | Left out on purpose |

`DARK`, `FONT`, `DISPLAY` and `MUI` are gone: FamiOS's theme, the screen's
font and the Screen menu (or `SCREEN=`) take their place. `DEBUG`, `SCSI`,
`BRIEF`, `FULL` and `WHICH` work as before.

## Stack

The window needs about 5 KB of stack and runs on one of its own (32 KB) when
the Shell gives less. The reports need 1.5 KB.

## Benchmark scores

The reference values were measured with the classic program's compiler. The
FamiOS toolchain's own Dhrystone code scored 17% lower on the same emulated
68040, so `dhrystone.s` holds the classic compiler's code for the Dhrystone
functions, byte for byte. The two helpers they call (string compare, multiply)
and where the code lies in memory are not the same; the 0.6% left below is
repeatable, and which of the two causes it has not been found out.
On a cycle-exact emulated A1200 with a 68882 (20 December 2026):

| | Classic | FamiOS |
| --- | --- | --- |
| Dhrystones | 7071 | 7113 |
| MIPS | 4.02 | 4.04 |
| MFLOPS | 0.26 | 0.26 |
| Chip / Fast / ROM MB/s | 6.65 / 15.96 / 15.96 | 6.65 / 15.96 / 15.95 |

On a real A1200 with Emu68 1.1.0-beta.2 the score of either program moves by
up to 9% from one run to the next. In seven pairs of runs, the classic program
always first, FamiOS was lower each time: by 0.7% to 2.0% in six, by 8.2% in
one (averages 1513051 and 1478334). MFLOPS varied within the same range for
both (two pairs) and the memory speeds were equal.

Make `dhrystone.s` again whenever `../src/dhry*` or the classic compiler
changes.
