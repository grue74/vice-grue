/*
 * c128cpusc.c - Emulation of the 8502 processor, cycle by cycle (x128sc).
 *
 * Written by
 *  Ettore Perazzoli <ettore@comm2000.it>
 *  Andreas Boose <viceteam@t-online.de>
 *  Marco van den Heuvel <blackystardust68@yahoo.com>
 *
 * This file is part of VICE, the Versatile Commodore Emulator.
 * See README for copyright notice.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA
 *  02111-1307  USA.
 *
 */

/* The C128 counterpart of c64/c64cpusc.c: both use the CPU core in
   mainc64cpu.c, which runs the VIC-II one cycle at a time.

   2 MHz ($D030 bit 0), as measured on a real PAL C128 with fasttime.asm:
   - The 8502 does two cycles per system cycle. The second one overlaps the
     fetch phase of the VIC-II's next cycle, so it is missing in front of each of
     the five refresh cycles of a raster line.
   - An access to $D000-$DFFF with I/O visible waits for the start of a system
     cycle. The next CPU cycle can use the second half of that cycle. RAM and
     ROM accesses never wait. The dummy accesses of an instruction count too.
   - A write to $D030 changes the speed from the next system cycle on, in both
     directions: after the switch to 1 MHz one more CPU cycle fits into the
     second half of the write's system cycle.
   - BA does not stop the 8502, neither for bad lines nor for sprites. Back at
     1 MHz it waits for the rest of them, from the second system cycle on. If BA
     is low in the first 2 MHz system cycle, the 8502 loses one CPU cycle.
   - An interrupt (IRQ or NMI) needs the same number of CPU cycles as at 1 MHz. If
     the 8502 did two cycles in the system cycle before, the second of them counts
     already; not if it only waited there for an I/O access (fastirq.asm). With a
     new CIA (8521, 6526A) the second one does not count: at 1 MHz its interrupt
     comes a cycle earlier than from an old one, but really it is only half a cycle.
     (Measured on a PAL C128 with a new CIA 1; the NMI of CIA 2 is taken to be alike.)
   - A REU transfer runs at 1 MHz and doesn't wait for bad lines or sprites at
     2 MHz. It has the bus from the write that starts it: the 8502 stops at its
     next read, the first byte goes in the next system cycle, and the read is done
     in the second half of the last one, or after it if that is a refresh cycle.
     A write doesn't stop: the second one of an inc $ff00 is lost and takes no
     extra time. A write to $FF00 in the second half of a system cycle doesn't
     start a transfer (reutime.asm, reutime2.asm, reutime3.asm, measured with the
     REU of a 1541 Ultimate-II+). */

#include "vice.h"

#include <stdio.h>

#include "alarm.h"
#include "c128cpusc.h"
#include "c128.h"
#include "c64turbo.h"
#include "cia.h"
#include "interrupt.h"
#include "log.h"
#include "mainc64cpu.h"
#include "maincpu.h"
#include "mem.h"
#include "monitor.h"
#include "mos6510.h"
#include "reu.h"
#include "snapshot.h"
#include "c128mem.h"
#include "c128mmu.h"
#include "vicii.h"
#include "vicii-chip-model.h"
#include "vicii-cycle.h"
#include "viciitypes.h"
#include "z80.h"

/* ------------------------------------------------------------------------- */

/* Global clock counter.  */
CLOCK maincpu_clk = 0L;
/* if != 0, exit when this many cycles have been executed */
CLOCK maincpu_clk_limit = 0L;

#define REWIND_FETCH_OPCODE(clock) /*clock-=2*/

/* Mask: BA low */
int maincpu_ba_low_flags = 0;

/* mainc64cpu.c counts its cycles with these: CPU cycles per system cycle (2 at
   2 MHz, except for refresh cycles), and those done in the current one. The 2 MHz
   mode uses the interface of the Ultimate 64 turbo (c64/c64turbo.c in x64sc). */
int maincpu_turbo_div = 1;
int maincpu_turbo_cycle = 0;

/* The CPU did two cycles in the previous system cycle */
static int two_cycles_before = 0;
int c64turbo_badlines = 1;
int c64turbo_io_check = 1;

/* The previous system cycle was a 2 MHz one */
static int fast_before = 0;

/* The warning about wrong bytes from the stack is out, see stack_fault_lost_bits() */
static int stack_fault_logged = 0;

/* CPU cycles that fit into the system cycle that starts now */
inline static int cycles_per_system_cycle(void)
{
    unsigned int next = vicii.raster_cycle + 1;

    if (!vicii.fastmode) {
        return 1;
    }
    return (next < vicii.cycles_per_line && cycle_is_refresh(vicii.cycle_table[next])) ? 1 : 2;
}

void c64turbo_reset(void)
{
    maincpu_turbo_div = 1;
    maincpu_turbo_cycle = 0;
    two_cycles_before = 0;
    stack_fault_logged = 0;
}

/* Does this access to $Dxxx need a system cycle? At 1 MHz only the VIC-II is
   interesting, because of $D030. */
int c64turbo_is_io(unsigned int addr)
{
    return (vicii.fastmode || (addr & 0x0c00) == 0) && c128_mem_io_visible();
}

int c64turbo_register_read(unsigned int addr, uint8_t *value)
{
    return 0;
}

void c64turbo_register_store(unsigned int addr, uint8_t value)
{
}

uint8_t c64turbo_iec_outputs(void)
{
    return 0;
}

void c64turbo_iec_load(unsigned int addr, uint8_t value)
{
}

void c64turbo_iec_store(unsigned int addr, uint8_t old_outputs)
{
}

/* ------------------------------------------------------------------------- */

/* 2 MHz hooks of the common C128 code: the CPU core itself makes I/O accesses
   wait, see c64turbo_is_io() */

void vicii_clock_read_stretch(void)
{
}

void vicii_clock_write_stretch(void)
{
}

int vicii_get_half_cycle(void)
{
    return -1;
}

/* ------------------------------------------------------------------------- */

/* The byte on the CPU's data bus, for the VIC-IIe */
static unsigned int cpu_read_addr = 0;

/* A stack page in bank 1, while page 0 is in page 1 of bank 0: at 2 MHz a read right after another access to page 0
   or 1 can come from a wrong page (not a second read of the same address, as in INC $0100,X). Its number is the right
   one with some of the 1 bits 0; the offset is right. More 1 bits in the page number: more wrong reads. Which bits are
   lost changes from read to read. Measured on a real PAL C128 (fastwho.asm, fastwho2.asm): pages $FF, $BF, $7F are
   wrong in 9 of 10 reads, $10 or $40 never after an access to page 1. The numbers are a fit to that (whofit2.py),
   64 = the standard deviation of a bit's own noise. Not in here: the address of the code changes the rate on the real
   machine, and INC $0100,X loses a write now and then. */
static const struct {
    int per_one;       /* for every 1 bit in the page number */
    int common;        /* noise that all the bits share */
    int limit[8];
} lost_bits_fit[2] = {
    { 109, 191, { 1159, 645, 495, 645, 1289, 389, 214, 183 } },             /* after page 0 */
    { 948, 1177, { 7603, 6702, 6631, 6712, 7654, 6512, 5576, 5622 } }       /* after page 1 */
};

/* About a normal distribution with a standard deviation of 64. It comes from the clock, so that a recorded
   session plays back the same. */
static int stack_fault_noise(uint32_t *seed)
{
    int i, sum = 0;

    for (i = 0; i < 3; i++) {
        *seed ^= *seed << 13;
        *seed ^= *seed >> 17;
        *seed ^= *seed << 5;
        sum += (int)((*seed >> 16) & 127) - 64;
    }
    return sum;
}

static uint8_t stack_fault_lost_bits(int after_page)
{
    uint32_t seed = ((uint32_t)maincpu_clk * 2 + (uint32_t)(maincpu_turbo_cycle & 1)) * 2654435761U ^ 0x5bd1e995U;
    uint8_t page = c128_mem_page_1_conflict, lost = 0;
    int bit, level;

    if (seed == 0) {
        seed = 1;
    }
    level = lost_bits_fit[after_page].common * stack_fault_noise(&seed) / 64;
    for (bit = 0; bit < 8; bit++) {
        if (page & (1 << bit)) {
            level += lost_bits_fit[after_page].per_one;
        }
    }
    for (bit = 0; bit < 8; bit++) {
        if ((page & (1 << bit)) && level + stack_fault_noise(&seed) > lost_bits_fit[after_page].limit[bit]) {
            lost |= (uint8_t)(1 << bit);
        }
    }
    if (lost && !stack_fault_logged) {
        stack_fault_logged = 1;
        log_warning(LOG_DEFAULT, "C128: the program reads wrong bytes from the stack at 2 MHz, as on a real C128: page 0 is in page 1 and page 1 is in bank 1. Use 1 MHz there, or a stack page in bank 0.");
    }
    return lost;
}

inline static void cpu_reads(unsigned int addr)
{
    if (c128_mem_page_1_conflict) {
        c128_mem_page_1_lost_bits = (vicii.fastmode && (addr >> 8) == 1 && cpu_read_addr < 0x200 && cpu_read_addr != addr)
                                    ? stack_fault_lost_bits((int)(cpu_read_addr >> 8)) : 0;
    }
    cpu_read_addr = addr;
}
#define CPU_READ_ADDR(addr) cpu_reads((unsigned int)(addr))
#define CPU_BUS(value) (vicii.last_cpu_val = (value))

#define IRQ_SEEN_EARLY() (two_cycles_before && maincpu_turbo_cycle == 0 && !c128cpusc_irq_is_late())
#define NMI_SEEN_EARLY() (two_cycles_before && maincpu_turbo_cycle == 0 && !nmi_is_late())

/* The interrupt comes from a new CIA: half a cycle later than irq_clk tells */
int c128cpusc_irq_is_late(void)
{
    cia_context_t *cia1 = machine_context.cia1;

    return cia1->model != CIA_MODEL_6526
           && (maincpu_int_status->pending_int[cia1->int_num] & IK_IRQ)
           && !(maincpu_int_status->pending_int[vicii.int_num] & IK_IRQ);
}

static int nmi_is_late(void)
{
    cia_context_t *cia2 = machine_context.cia2;

    return cia2->model != CIA_MODEL_6526
           && (maincpu_int_status->pending_int[cia2->int_num] & IK_NMI);
}

/* The next system cycle */
inline static void system_cycle(void)
{
    int ba_low;

    /* not if it only waited in the second one, for an I/O access */
    two_cycles_before = maincpu_turbo_div == 2 && maincpu_turbo_cycle >= 2;
    maincpu_clk++;
    /* the CPU's second cycle is in the VIC-II's next fetch */
    vicii.phi1_from_cpu = fast_before && maincpu_turbo_div == 2;
    vicii.phi2_from_cpu = fast_before;
    if (maincpu_turbo_div == 1) {
        vicii.phi2_cpu_val = vicii.last_cpu_val;
    }
    ba_low = vicii_cycle();
    vicii.phi1_from_cpu = 0;
    maincpu_ba_low_flags &= ~MAINCPU_BA_LOW_VICII;
    maincpu_turbo_cycle = 0;
    maincpu_turbo_div = cycles_per_system_cycle();

    if (ba_low && !fast_before) {
        if (!vicii.fastmode) {
            maincpu_ba_low_flags |= MAINCPU_BA_LOW_VICII;
        } else if (maincpu_turbo_div == 2) {
            /* just switched to 2 MHz: BA still takes one CPU cycle */
            maincpu_turbo_div = 1;
        } else {
            /* the same, but this cycle had only one */
            while (maincpu_clk >= alarm_context_next_pending_clk(maincpu_alarm_context)) {
                alarm_context_dispatch(maincpu_alarm_context, maincpu_clk);
            }
            maincpu_clk++;
            vicii_cycle();
            maincpu_turbo_div = cycles_per_system_cycle();
        }
    }
    fast_before = vicii.fastmode;
}

#define SYSTEM_CYCLE() system_cycle()

/* The next system cycle, with nothing for the CPU to do in this one any more */
static void idle_system_cycle(void)
{
    while (maincpu_clk >= alarm_context_next_pending_clk(maincpu_alarm_context)) {
        alarm_context_dispatch(maincpu_alarm_context, maincpu_clk);
    }
    system_cycle();
    two_cycles_before = 0;
}

/* The bus is taken from the CPU: a REU transfer starts with a system cycle */
static void cpu_stops(void)
{
    if (maincpu_turbo_cycle > 0) {
        idle_system_cycle();
    }
}
#define CPU_STOPS() cpu_stops()

/* After BA low or a REU transfer. maincpu_clk is the system cycle after it. */
static void cpu_goes_on(void)
{
    two_cycles_before = 0;
    fast_before = vicii.fastmode;
    maincpu_turbo_div = cycles_per_system_cycle();

    if (vicii.fastmode) {
        maincpu_ba_low_flags &= ~MAINCPU_BA_LOW_VICII;
        /* -1: the second half of the last system cycle; a refresh cycle has none */
        if (!cycle_is_refresh(vicii.cycle_table[vicii.raster_cycle])) {
            maincpu_turbo_cycle = -1;
        }
    }
}
#define CPU_GOES_ON() cpu_goes_on()

/* The REU looks at the bus once per system cycle, so it misses a write to $FF00
   in the CPU's second cycle */
#define REU_SEES_WRITE() (maincpu_turbo_cycle == 0)

static void check_ba_now(void);

/* The CPU writes while the transfer has the bus already: if that isn't in the
   rest of the system cycle, it is in the transfer's first one */
static void write_lost_in_dma(void)
{
    if (maincpu_turbo_cycle <= 0 && (maincpu_ba_low_flags & MAINCPU_BA_LOW_REU)) {
        check_ba_now();
        maincpu_turbo_cycle--;
    }
}
#define WRITE_LOST_IN_DMA() write_lost_in_dma()

/* At 2 MHz the VIC-IIe doesn't ask for the bus */
static int cycle_reu(void)
{
    int ba = vicii_cycle_reu();

    return vicii.fastmode ? 0 : ba;
}

/* The first cycle with BA low as the REU sees it: sprite 0's comes too late for its cycle */
static int reu_ba_low_first(void)
{
    return vicii_ba_low_first() || vicii_ba_low_after_late();
}

/* BA low stops the CPU in a read: the byte stays on its bus */
inline static void steal_cycles_bus_held(void)
{
    vicii.phi2_cpu_val = c128_mem_held_byte((uint16_t)cpu_read_addr);
    vicii_steal_cycles();
}
#define VICII_STEAL_CYCLES() steal_cycles_bus_held()

/* An I/O access is the first CPU cycle of its system cycle */
#define TURBO_IO_CYCLE() 0

/* One CPU cycle. The interrupt delays are counted in CPU cycles. */
#define CLK_INC()                                          \
    do {                                                   \
        interrupt_delay();                                 \
        if (++maincpu_turbo_cycle >= maincpu_turbo_div) {  \
            SYSTEM_CYCLE();                                \
        } else {                                           \
            vicii.phi2_cpu_val = vicii.last_cpu_val;       \
        }                                                  \
    } while (0)

/* One system cycle while the Z80 has the bus. Returns BA low; ba_late: half a cycle
   later than usual, because of sprite 0, whose DMA the VIC-II has switched on in this
   very cycle, or after 2 MHz. BA is hidden from the Z80 at 2 MHz and in the cycle
   after it (see z80.c). */
static int z80_after_fast = 0;

int c128cpusc_z80_cycle(int *ba_late)
{
    int sprite_dma = vicii.sprite_dma;
    int hidden = fast_before;
    int ba_low;

    maincpu_clk++;
    ba_low = vicii_cycle() && !hidden;
    fast_before = vicii.fastmode;
    *ba_late = ba_low && (z80_after_fast || (vicii.sprite_dma & ~sprite_dma & 1));
    z80_after_fast = hidden && !fast_before;

    return ba_low;
}

/* The 8502 has its reset vector to fetch when it gets the bus */
static int reset_vector_wanted = 0;

static uint8_t mem_read_check_ba(unsigned int addr);

/* The Z80 runs until it hands the bus back to the 8502. A snapshot that is loaded in
   the meantime can stop it: the 8502's state is the one from the snapshot then. */
static void run_z80(void)
{
    int ba_low;

    do {
        if (!z80_is_resumed()) {
            maincpu_turbo_cycle = 0;
            z80_after_fast = 0;
        }
        ba_low = z80_mainloop_sc(maincpu_int_status, maincpu_alarm_context,
                                 maincpu_ba_low_flags & MAINCPU_BA_LOW_VICII);
        /* the 8502 may be about to start the Z80 in the snapshot, too */
    } while (ba_low < 0 && !(mmu[5] & 1));

    if (ba_low < 0) {
        return;
    }

    if (ba_low) {
        maincpu_ba_low_flags |= MAINCPU_BA_LOW_VICII;
    } else {
        maincpu_ba_low_flags &= ~MAINCPU_BA_LOW_VICII;
    }
    maincpu_turbo_div = cycles_per_system_cycle();

    if (reset_vector_wanted) {
        unsigned int addr;

        reset_vector_wanted = 0;
        addr = mem_read_check_ba(0xfffc);
        addr |= mem_read_check_ba(0xfffd) << 8;
        MOS6510_REGS_SET_PC(&maincpu_regs, (uint16_t)addr);
    }
}

#define DMA_FUNC run_z80()

/* The Z80 starts first after a reset. The 8502 fetches its reset vector when it
   gets the bus, from the memory map the Z80 has set up (C64 or C128 mode). */
#define DMA_ON_RESET                   \
    EXPORT_REGISTERS();                \
    reset_vector_wanted = 1;           \
    DMA_FUNC;                          \
    interrupt_ack_dma(CPU_INT_STATUS); \
    IMPORT_REGISTERS();

/* ------------------------------------------------------------------------- */

int c128cpusc_snapshot_write(snapshot_module_t *m)
{
    if (0
        || SMW_B(m, (uint8_t)maincpu_turbo_div) < 0
        || SMW_DW(m, (uint32_t)maincpu_turbo_cycle) < 0
        || SMW_B(m, (uint8_t)two_cycles_before) < 0
        || SMW_B(m, (uint8_t)fast_before) < 0
        || SMW_B(m, (uint8_t)z80_after_fast) < 0
        || SMW_B(m, (uint8_t)reset_vector_wanted) < 0
        || SMW_W(m, (uint16_t)cpu_read_addr) < 0
        || SMW_DW(m, (uint32_t)vicii.testmode_delay) < 0
        || SMW_DW(m, (uint32_t)vicii.line_counter_ran) < 0
        || SMW_DW(m, (uint32_t)vicii.line_counter_skip) < 0
        || SMW_DW(m, (uint32_t)vicii.phi2_from_cpu) < 0
        || SMW_B(m, vicii.phi2_cpu_val) < 0
        || SMW_DW(m, (uint32_t)vicii.matrix_from_cpu) < 0
        || SMW_B(m, vicii.last_cpu_val) < 0) {
        return -1;
    }
    return 0;
}

int c128cpusc_snapshot_read(snapshot_module_t *m)
{
    uint16_t addr;

    if (0
        || SMR_B_INT(m, &maincpu_turbo_div) < 0
        || SMR_DW_INT(m, &maincpu_turbo_cycle) < 0
        || SMR_B_INT(m, &two_cycles_before) < 0
        || SMR_B_INT(m, &fast_before) < 0
        || SMR_B_INT(m, &z80_after_fast) < 0
        || SMR_B_INT(m, &reset_vector_wanted) < 0
        || SMR_W(m, &addr) < 0
        || SMR_DW_INT(m, &vicii.testmode_delay) < 0
        || SMR_DW_INT(m, &vicii.line_counter_ran) < 0
        || SMR_DW_INT(m, &vicii.line_counter_skip) < 0
        || SMR_DW_INT(m, &vicii.phi2_from_cpu) < 0
        || SMR_B(m, &vicii.phi2_cpu_val) < 0
        || SMR_DW_INT(m, &vicii.matrix_from_cpu) < 0
        || SMR_B(m, &vicii.last_cpu_val) < 0) {
        return -1;
    }
    cpu_read_addr = addr;
    return 0;
}

/* ------------------------------------------------------------------------- */

/* ANE and LXA use the constants of x64sc ($EF/$EE and $EE). A real 8502 (PAL
   C128) gave $EE for LXA in 65536 of 65536 tries at 1 and 2 MHz, and $EE or $EF
   for ANE. The old c128cpu.c has other values. */

void c128cpusc_init(void)
{
    reu_ba_register(cycle_reu, vicii_steal_cycles, &maincpu_ba_low_flags, MAINCPU_BA_LOW_REU);
    reu_ba_register_read(c128_mem_dma_read_ba_low, vicii_ba_low_hides_io);
    reu_ba_register_first(reu_ba_low_first, vicii_ba_low_late);
}

/* Skip cycle implementation */

#define SKIP_CYCLE 0

/* Opcode info updated in FETCH_OPCODE.
   Needed for CLI/SEI detection in vicii_steal_cycles. */
#define OPCODE_UPDATE_IN_FETCH


/* opcode_t etc */

#if !defined WORDS_BIGENDIAN && defined ALLOW_UNALIGNED_ACCESS

#define opcode_t uint32_t

#define p0 (opcode & 0xff)
#define p1 ((opcode >> 8) & 0xff)
#define p2 (opcode >> 8)

#define SET_OPCODE(o) (opcode) = o;

#else /* WORDS_BIGENDIAN || !ALLOW_UNALIGNED_ACCESS */

#define opcode_t         \
    struct {             \
        uint8_t ins;        \
        union {          \
            uint8_t op8[2]; \
            uint16_t op16;   \
        } op;            \
    }

#define p0 (opcode.ins)
#define p2 (opcode.op.op16)

#ifdef WORDS_BIGENDIAN

#define p1 (opcode.op.op8[1])

#define SET_OPCODE(o)                          \
    do {                                       \
        opcode.ins = (o) & 0xff;               \
        opcode.op.op8[1] = ((o) >> 8) & 0xff;  \
        opcode.op.op8[0] = ((o) >> 16) & 0xff; \
    } while (0)

#else /* !WORDS_BIGENDIAN */

#define p1 (opcode.op.op8[0])

#define SET_OPCODE(o)                          \
    do {                                       \
        opcode.ins = (o) & 0xff;               \
        opcode.op.op8[0] = ((o) >> 8) & 0xff;  \
        opcode.op.op8[1] = ((o) >> 16) & 0xff; \
    } while (0)

#endif

#endif /* WORDS_BIGENDIAN || !ALLOW_UNALIGNED_ACCESS */

/* HACK: memmap updates for the reg_pc < bank_limit case */
#ifdef FEATURE_CPUMEMHISTORY
#define MEMMAP_UPDATE(addr) memmap_mem_update(addr, 0, 0) /* FIXME: is this a dummy access or not? */
#else
#define MEMMAP_UPDATE(addr)
#endif

/* Byte n of the instruction, read directly from memory */
#define FETCH_CHECK_BA(n)                     \
    do {                                      \
        CPU_READ_ADDR(reg_pc + (n));          \
        check_ba();                           \
        CPU_BUS(*(bank_base + reg_pc + (n))); \
    } while (0)

/* FETCH_OPCODE implementation(s) */
#if USE_MMU_TRANSLATE
#if !defined WORDS_BIGENDIAN && defined ALLOW_UNALIGNED_ACCESS
#define FETCH_OPCODE(o)                                        \
    do {                                                       \
        if (((int)reg_pc) < bank_limit && !vicii.fastmode) { \
            FETCH_CHECK_BA(0);                                 \
            o = (*((uint32_t *)(bank_base + reg_pc)) & 0xffffff); \
            MEMMAP_UPDATE(reg_pc);                             \
            SET_LAST_OPCODE(p0);                               \
            CLK_INC();                                         \
            FETCH_CHECK_BA(1);                                 \
            CLK_INC();                                         \
            if (fetch_tab[o & 0xff]) {                         \
                FETCH_CHECK_BA(2);                             \
                CLK_INC();                                     \
            }                                                  \
        } else {                                               \
            o = LOAD(reg_pc);                                  \
            SET_LAST_OPCODE(p0);                               \
            CLK_INC();                                         \
            o |= LOAD(reg_pc + 1) << 8;                        \
            CLK_INC();                                         \
            if (fetch_tab[o & 0xff]) {                         \
                o |= (LOAD(reg_pc + 2) << 16);                 \
                CLK_INC();                                     \
            }                                                  \
        }                                                      \
    } while (0)

#else /* WORDS_BIGENDIAN || !ALLOW_UNALIGNED_ACCESS */
#define FETCH_OPCODE(o)                                          \
    do {                                                         \
        if (((int)reg_pc) < bank_limit && !vicii.fastmode) {   \
            FETCH_CHECK_BA(0);                                   \
            (o).ins = *(bank_base + reg_pc);                     \
            MEMMAP_UPDATE(reg_pc);                               \
            SET_LAST_OPCODE(p0);                                 \
            CLK_INC();                                           \
            FETCH_CHECK_BA(1);                                   \
            (o).op.op16 = *(bank_base + reg_pc + 1);             \
            CLK_INC();                                           \
            if (fetch_tab[(o).ins]) {                            \
                FETCH_CHECK_BA(2);                               \
                (o).op.op16 |= (*(bank_base + reg_pc + 2) << 8); \
                CLK_INC();                                       \
            }                                                    \
        } else {                                                 \
            (o).ins = LOAD(reg_pc);                              \
            SET_LAST_OPCODE(p0);                                 \
            CLK_INC();                                           \
            (o).op.op16 = LOAD(reg_pc + 1);                      \
            CLK_INC();                                           \
            if (fetch_tab[(o).ins]) {                            \
                (o).op.op16 |= (LOAD(reg_pc + 2) << 8);          \
                CLK_INC();                                       \
            }                                                    \
        }                                                        \
    } while (0)

#endif /* WORDS_BIGENDIAN || !ALLOW_UNALIGNED_ACCESS */
#else
#if !defined WORDS_BIGENDIAN && defined ALLOW_UNALIGNED_ACCESS
#define FETCH_OPCODE(o)                                        \
    do {                                                       \
            o = LOAD_OPCODE(reg_pc);                           \
            SET_LAST_OPCODE(p0);                               \
            CLK_INC();                                         \
            o |= LOAD(reg_pc + 1) << 8;                        \
            CLK_INC();                                         \
            if (fetch_tab[o & 0xff]) {                         \
                o |= (LOAD(reg_pc + 2) << 16);                 \
                CLK_INC();                                     \
            }                                                  \
    } while (0)

#else /* WORDS_BIGENDIAN || !ALLOW_UNALIGNED_ACCESS */
#define FETCH_OPCODE(o)                                          \
    do {                                                         \
            (o).ins = LOAD_OPCODE(reg_pc);                       \
            SET_LAST_OPCODE(p0);                                 \
            CLK_INC();                                           \
            (o).op.op16 = LOAD(reg_pc + 1);                      \
            CLK_INC();                                           \
            if (fetch_tab[(o).ins]) {                            \
                (o).op.op16 |= (LOAD(reg_pc + 2) << 8);          \
                CLK_INC();                                       \
            }                                                    \
    } while (0)

#endif /* WORDS_BIGENDIAN || !ALLOW_UNALIGNED_ACCESS */

#endif

#define HAVE_Z80_REGS

#include "../mainc64cpu.c"
