/*
 * z80.c
 *
 * Written by
 *  Andreas Boose <viceteam@t-online.de>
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

#include "vice.h"

#include <stdlib.h>

#include "6510core.h"
#include "alarm.h"
#include "daa.h"
#include "debug.h"
#include "interrupt.h"
#include "log.h"
#include "maincpu.h"
#include "monitor.h"
#include "types.h"
#include "z80.h"
#include "z80mem.h"
#include "z80regs.h"
#include "snapshot.h"

/*#define DEBUG_Z80*/

#define CLK maincpu_clk

#ifdef X128SC
#include "c128cpusc.h"
#include "viciitypes.h"
#endif

/* FIXME: Is this correct at all? */
#define ORIGIN_MEMSPACE (e_comp_space)

static int dma_request = 0;

static int z80_running = 0;     /* the Z80 has the bus */
static int z80_stopped = 0;     /* a snapshot in which the 8502 has it was loaded in the meantime */
static int z80_resumed = 0;     /* and the other way round */

#if USE_MMU_TRANSLATE
static uint8_t *z80_bank_base;
static int z80_bank_limit;
#endif

static void z80core_reset(void);
#ifdef X128SC
static uint16_t z80_get_pc(void);
static int opcode_fetched;
static int interrupt_acknowledged;
#endif

void z80_trigger_dma(void)
{
    dma_request = 1;
}

void z80_reset(void)
{
#ifdef X128SC
    opcode_fetched = 0;
    interrupt_acknowledged = 0;
#endif
    z80core_reset();
}

#if USE_MMU_TRANSLATE
inline static uint8_t *z80mem_read_base(int addr)
{
    uint8_t *p = _z80mem_read_base_tab_ptr[addr >> 8];

    if (p == 0) {
        return p;
    }

    return p - (addr & 0xff00);
}

inline static int z80mem_read_limit(int addr)
{
    return z80mem_read_limit_tab_ptr[addr >> 8];
}
#endif

#if USE_MMU_TRANSLATE
#define JUMP(addr)                                      \
    do {                                                \
        z80_reg_pc = (addr);                            \
        z80_bank_base = z80mem_read_base(z80_reg_pc);   \
        z80_bank_limit = z80mem_read_limit(z80_reg_pc); \
        reg_wz = addr;                                  \
    } while (0)
#else
#define JUMP(addr)                                      \
    do {                                                \
        z80_reg_pc = (addr);                            \
        reg_wz = addr;                                  \
    } while (0)
#endif

#define LOAD(addr) ((uint32_t)(*_z80mem_read_tab_ptr[(addr) >> 8])((uint16_t)(addr)))

#define STORE(addr, value) (*_z80mem_write_tab_ptr[(addr) >> 8])((uint16_t)(addr), (uint8_t)(value))

/* undefine IN and OUT first for platforms that have them already defined as something else */
#undef IN
#define IN(addr) (io_read_tab[(addr) >> 8])((uint16_t)(addr))

#undef OUT
#define OUT(addr, value) (io_write_tab[(addr) >> 8])((uint16_t)(addr), (uint8_t)(value))

#ifdef Z80_4MHZ
static int z80_half_cycle = 0;  /* stays 0 in x128sc */

#ifdef X128SC
static int t_wanted;
#endif

inline static CLOCK z80cpu_clock_add(CLOCK clock, int amount)
{
#ifdef X128SC
    /* the clock moves with the machine cycles, see below */
    t_wanted += amount;

    return maincpu_clk;
#else
/*
    CLOCK tmp_clock = clock;
    int left = amount;

    while (left > 0) {
        if (left >= (2 - z80_half_cycle)) {
            left -= (2 - z80_half_cycle);
            z80_half_cycle = 0;
            tmp_clock++;
        } else {
            z80_half_cycle += left;
        }
    }
*/
    CLOCK tmp_clock = z80_half_cycle + amount;
    z80_half_cycle = tmp_clock & 1;
    tmp_clock = clock + (tmp_clock >> 1);

    return tmp_clock;
#endif
}

/* There doesn't seem to be any clock stretching in Z80 mode as each memory
   or IO transaction operates at 1MHz. */
void z80_clock_stretch(void)
{
/*
    CLK++;
*/
}
#endif

#ifdef X128SC
/* ------------------------------------------------------------------------- */

/* When the Z80 does what, measured on a real C128 (PAL, 1 MHz) at every cycle
   of a raster line: 4158 measurements, all as described here.

   Time is counted in T-states, two per system cycle: cycle x is T 2x and 2x + 1.
   An instruction is a row of machine cycles of 3 to 6 T. One that ends at T e
   makes its access to the I/O chips in cycle (e - 3) / 2, rounded down.

   The Z80 gives the bus away only between two machine cycles. The VIC-II asks
   for it with BA; BA low in cycles a to b - 1 stops the Z80 when a machine cycle
   ends at T 2a + 2 to 2b + 2, and it goes on at T 2b + 3. If sprite 0 needs the
   bus for the first time the VIC-II finds that out in cycle a itself, and its
   request comes one T later.

   The 8502 hands over: its write to $D505 is in cycle w, the Z80 starts at
   T 2w + 5 (or when the VIC-II is done).
   The Z80 hands over: its OUT ends at T e. If e is even, or if the VIC-II has the
   bus, it stops there. If e is odd it does not know yet and still fetches the next
   opcode, which it executes when it runs again. If it stops at T g, the 8502 makes
   its first access in cycle g / 2.

   While 2 MHz is on ($D030 bit 0) the Z80 runs as fast as before, but doesn't see
   the VIC-II's requests. Switched on in cycle c, it goes on at T 2c + 6 if it was
   just stopping. After switching off in cycle c it sees from T 2c + 7 on whether
   BA is low, but not that BA has just gone high in cycle c + 3 or c + 4.

   An interrupt is taken after an instruction whose last machine cycle ends at T e
   if the line has been low since cycle (e - 2) / 2; waiting for the VIC-II after
   that machine cycle doesn't count, nor does the 8502's time after an OUT to $D505:
   the Z80 does one more instruction then. In interrupt mode 2 it finds $FF on the
   bus: the vector is at I * 256 + $FF, low byte first. EI holds interrupts off for one instruction.

   While 2 MHz is on, what the Z80 writes can get into another byte of RAM as well.
   It looks as if RAM is still being written when the address changes to the one the
   Z80 needs next, N (the bus itself was not measured, only what is in RAM afterwards):
   - An OUT or a write to memory that ends at an odd T: the byte also goes to the
     page of N, with the low byte of the address (or port) just written to.
   - A write to memory that ends at an even T: the byte also goes to N itself. If that
     is the next instruction, the Z80 executes what it has just written there.
   - An OUT that ends at an even T, a write followed by T-states without an access (LDI),
     and reads: nothing.
   The register or byte that was meant gets it in any case. Seen in 42 to 63 of 63
   tries, in both RAM banks, and never at 1 MHz; here it always happens. The same C128
   passed a test program three days earlier that shows this now, and not every C128
   showed it. When N is in the Z80's ROM, a write to memory that ends at an odd T
   goes to RAM below $1000, not to $Dxxx as the Z80's own writes there. For an OUT
   then, two bytes changed that fit no rule ($4948 and $C948 for port $D848, N = $091B):
   not done here.

   With an empty cartridge port the C128 does it, too. For the odd T, the page is often
   a mix of the old and the new address ($52 for $56, $70 for $64), and with a cartridge
   it varies, as do some bits of the byte. Here it is always the page of N.

   Two things measured on the C128 that are not here:
   - A REU transfer started by the Z80 does not stop it. It goes on, and takes the
     bytes of the transfer for its instructions. Here the transfer waits until the
     8502 has the bus.
   - A test program that handed over with the 8502 at 2 MHz crashed the computer. */

#define M_LENGTH 0x0f           /* T-states */
#define M_ACCESS 0x10           /* has the instruction's next memory or I/O access */
#define M_TAKEN  0x20           /* one T longer if an access follows (CALL cc) */

static uint8_t mcycle[16];      /* the machine cycles of the current instruction */
static int mcycle_count = 0;
static int mcycle_next = 0;
static int mcycle_ending = 0;   /* the bus has not been checked at the end of the last one */
static int t_wanted = 0;        /* length of the instruction so far, from CLK_ADD */
static int t_done = 0;          /* the same from the machine cycles */

static CLOCK z80_t = 0;         /* T-state, the end of the last machine cycle */
static CLOCK z80_t_int = 0;     /* the same before waiting for the VIC-II: interrupts are seen then */
static CLOCK z80_t_clk = 0;     /* maincpu_clk that belongs to it */

static int bus_ba_low = 0;      /* BA in the last cycle */
static int bus_ba_was_low = 0;  /* and in the one before */
static int bus_ba_late = 0;     /* BA went low in the last cycle, later than usual */

static int fast_seen = 0;       /* the 2 MHz bit */
static CLOCK fast_t = 0;        /* it stops the VIC-II's requests from here */

static int opcode_fetched = 0;  /* length of the opcode fetch done before the 8502 got the bus */
static uint8_t opcode_latch = 0;
static int interrupt_acknowledged = 0;  /* the same for the first machine cycle of an interrupt */

/* The byte that is also written elsewhere at 2 MHz, see above */
#define STRAY_NONE 0
#define STRAY_LOW  1            /* to the page of the next address */
#define STRAY_NEXT 2            /* to the next address */

static int stray = STRAY_NONE;
static int stray_io = 0;        /* it was an OUT */
static uint8_t stray_low = 0;
static uint8_t stray_value = 0;

static void mcycles_clear(void)
{
    mcycle_count = 0;
    mcycle_next = 0;
    mcycle_ending = 0;
    t_wanted = 0;
    t_done = 0;
}

/* Something else may have moved the clock (DMA, reset) */
static void bus_sync_clock(void)
{
    if (maincpu_clk != z80_t_clk) {
        z80_t_int = 2 * maincpu_clk + (z80_t_int - 2 * z80_t_clk);
        z80_t = 2 * maincpu_clk + (z80_t - 2 * z80_t_clk);
        z80_t_clk = maincpu_clk;
    }
}

static void bus_run_cycle(void)
{
    int late;
    int low = c128cpusc_z80_cycle(&late);

    bus_ba_was_low = bus_ba_low && !bus_ba_late;
    bus_ba_late = late && !bus_ba_low;
    bus_ba_low = low;
    z80_t_clk = maincpu_clk;
}

static void bus_run_until(CLOCK clk)
{
    while (maincpu_clk < clk) {
        bus_run_cycle();
    }
}

/* Does the VIC-II have the bus when a machine cycle ends now? */
static int bus_taken(void)
{
    bus_run_until((z80_t - 2) >> 1);
    if (fast_seen && z80_t >= fast_t) {
        return 0;
    }
    if (bus_ba_low) {
        return !bus_ba_late || (z80_t & 1);
    }
    return bus_ba_was_low && !(z80_t & 1);
}

/* Between two machine cycles: wait for the VIC-II */
static void mcycle_end(void)
{
    int late;

    mcycle_ending = 0;
    z80_t_int = z80_t;
    if (vicii.fastmode != fast_seen) {
        /* this machine cycle has written it */
        fast_seen = vicii.fastmode;
        fast_t = 2 * ((z80_t - 3) >> 1) + 6;
    }
    if (bus_taken()) {
        if (fast_seen) {
            z80_t = fast_t;
            return;
        }
        late = bus_ba_late;
        while (bus_ba_low) {
            bus_run_cycle();
            /* a request of one cycle, the rest of it was hidden by 2 MHz */
            late = late && !bus_ba_low;
        }
        z80_t = 2 * maincpu_clk + (late ? 2 : 3);
    }
}

static void mcycle_run(int length)
{
    if (mcycle_ending) {
        mcycle_end();
    }
    z80_t += length;
    t_done += length;
    mcycle_ending = 1;
}

/* Go to the cycle of the instruction's next memory or I/O access */
static void mcycle_access(void)
{
    bus_sync_clock();
    while (mcycle_next < mcycle_count) {
        int m = mcycle[mcycle_next++];

        mcycle_run((m & M_LENGTH) + ((m & M_TAKEN) ? 1 : 0));
        if (m & M_ACCESS) {
            bus_run_until((z80_t - 3) >> 1);
            return;
        }
    }
    log_error(LOG_DEFAULT, "Z80: access without a machine cycle, PC $%04x", z80_get_pc());
}

/* A write in the machine cycle that has just been done */
static void stray_begin(uint16_t addr, uint8_t value, int io)
{
    stray = STRAY_NONE;
    if (!fast_seen || (mcycle[mcycle_next - 1] & M_LENGTH) != (io ? 4 : 3)) {
        return;
    }
    if (z80_t & 1) {
        stray = STRAY_LOW;
    } else if (!io) {
        stray = STRAY_NEXT;
    }
    stray_io = io;
    stray_low = (uint8_t)addr;
    stray_value = value;
}

/* The Z80 goes on with this address */
static void stray_end(uint16_t next)
{
    static int warned = 0;
    uint16_t addr = (stray == STRAY_LOW) ? (uint16_t)((next & 0xff00) | stray_low) : next;
    int kind = stray;

    stray = STRAY_NONE;
    if (kind == STRAY_NONE || addr >= 0xff00) {
        /* $FFxx: not measured, and the MMU is there */
        return;
    }
    if (!warned) {
        warned = 1;
        log_warning(LOG_DEFAULT, "C128: the Z80 writes at 2 MHz, PC $%04x. On a real C128 the byte can get into another place in RAM as well, here $%04x. Use 1 MHz.", z80_get_pc(), addr);
    }
    if (kind == STRAY_LOW && next < 0x1000 && z80mem_config < 2) {
        if (!stray_io) {
            mem_ram[addr] = stray_value;
        }
        return;
    }
    (*_z80mem_write_tab_ptr[addr >> 8])(addr, stray_value);
}

/* The rest of the instruction */
static void mcycles_finish(void)
{
    bus_sync_clock();
    while (mcycle_next < mcycle_count && t_done + (mcycle[mcycle_next] & M_LENGTH) <= t_wanted) {
        stray = STRAY_NONE;
        mcycle_run(mcycle[mcycle_next++] & M_LENGTH);
    }
    if (t_done < t_wanted && mcycle_count == 0) {
        mcycle_run(t_wanted - t_done);  /* HALT */
    }
    if (t_done != t_wanted) {
        log_error(LOG_DEFAULT, "Z80: %d T-states instead of %d, PC $%04x", t_done, t_wanted, z80_get_pc());
        z80_t += t_wanted - t_done;
    }
    /* if the 8502 wants the bus, z80_hand_over() does the last one */
    if (mcycle_ending && !dma_request) {
        mcycle_end();
    }
    if (!dma_request) {
        mcycles_clear();
    }
}

static void mcycles_add(const char *m)
{
    /* one character per machine cycle: 3-6 = its length, a-c = 3-5 with an access,
       t = 3, or 4 if an access follows */
    for (; *m; m++) {
        if (*m >= 'a' && *m <= 'c') {
            mcycle[mcycle_count++] = (uint8_t)(M_ACCESS | (*m - 'a' + 3));
        } else if (*m == 't') {
            mcycle[mcycle_count++] = M_TAKEN | 3;
        } else {
            mcycle[mcycle_count++] = (uint8_t)(*m - '0');
        }
    }
}

/* Machine cycles after the CB prefix; indexed: (IX+d) */
static const char *mcycles_cb(int op, int indexed)
{
    int bit = (op & 0xc0) == 0x40;

    if (indexed) {
        return bit ? "435b" : "435ba";
    }
    if ((op & 7) != 6) {
        return "44";
    }
    return bit ? "44b" : "44ba";
}

static const char *mcycles_ed(int op)
{
    if ((op & 0xc0) == 0x40) {
        switch (op & 7) {
            case 0:                     /* IN r,(C) */
            case 1:                     /* OUT (C),r */
                return "44b";
            case 2:                     /* SBC/ADC HL,rr */
                return "4443";
            case 3:                     /* LD (nn),rr ; LD rr,(nn) */
                return "4433aa";
            case 5:                     /* RETN ; RETI */
                return "44aa";
            case 7:
                if (op < 0x60) {        /* LD A,I etc. */
                    return "45";
                }
                return op < 0x70 ? "44a4a" : "44";      /* RRD, RLD */
            default:
                return "44";
        }
    }
    /* the block instructions; the last 5 only when they repeat */
    if ((op & 0xe4) == 0xa0) {
        switch (op & 3) {
            case 0:                     /* LDI etc. */
                return "44ac5";
            case 1:                     /* CPI etc. */
                return "44a55";
            case 2:                     /* INI etc. */
                return "45ba5";
            default:                    /* OUTI etc. */
                return "45ab5";
        }
    }
    return "44";
}

static const char *mcycles_base(int op, int indexed)
{
    int row = op & 0xc7;

    if ((op & 0xc0) == 0x40 || (op & 0xc0) == 0x80) {
        /* LD r,r ; LD r,(HL) ; LD (HL),r ; ADD A,r etc. */
        if (op != 0x76 && ((op & 7) == 6 || (op & 0xf8) == 0x70)) {
            return indexed ? "435a" : "4a";
        }
        return "4";
    }
    switch (op) {
        case 0x10:                      /* DJNZ */
            return "535";
        case 0x18:                      /* JR */
        case 0x20:
        case 0x28:
        case 0x30:
        case 0x38:
            return "435";
        case 0x22:                      /* LD (nn),HL ; LD HL,(nn) */
        case 0x2a:
            return "433aa";
        case 0x32:                      /* LD (nn),A ; LD A,(nn) */
        case 0x3a:
            return "433a";
        case 0x34:                      /* INC (HL) ; DEC (HL) */
        case 0x35:
            return indexed ? "435ba" : "4ba";
        case 0x36:                      /* LD (HL),n */
            return indexed ? "435a" : "43a";
        case 0xc3:                      /* JP */
            return "433";
        case 0xc9:                      /* RET */
            return "4aa";
        case 0xcd:                      /* CALL */
            return "43taa";
        case 0xd3:                      /* OUT (n),A ; IN A,(n) */
        case 0xdb:
            return "43b";
        case 0xdd:                      /* the IX and IY prefixes */
        case 0xfd:
            return "4";
        case 0xe3:                      /* EX (SP),HL */
            return "4abac";
        case 0xf9:                      /* LD SP,HL */
            return "6";
    }
    switch (row) {
        case 0x01:                      /* LD rr,nn ; ADD HL,rr */
            return (op & 8) ? "443" : "433";
        case 0x02:                      /* LD (BC),A etc. */
            return "4a";
        case 0x03:                      /* INC rr ; DEC rr */
            return "6";
        case 0x06:                      /* LD r,n ; ADD A,n etc. */
        case 0xc6:
            return "43";
        case 0xc0:                      /* RET cc */
        case 0xc5:                      /* PUSH */
        case 0xc7:                      /* RST */
            return "5aa";
        case 0xc1:                      /* POP */
            return (op & 8) ? "4" : "4aa";
        case 0xc2:                      /* JP cc */
            return "433";
        case 0xc4:                      /* CALL cc */
            return "43taa";
    }
    return "4";
}

static void instruction_start(uint32_t opcode, int indexed)
{
    int op = opcode & 0xff;
    int op2 = (opcode >> 8) & 0xff;
    int fetched = opcode_fetched;

    /* after a DD or FD prefix: that one is done */
    mcycles_finish();
    opcode_fetched = 0;

    if (op == 0xcb) {
        mcycles_add(mcycles_cb(op2, indexed));
    } else if (op == 0xed) {
        mcycles_add(mcycles_ed(op2));
    } else {
        mcycles_add(mcycles_base(op, indexed));
    }
    if (fetched) {
        t_done = mcycle[0] & M_LENGTH;
        mcycle_next = 1;
    }
}

static void interrupt_start(int mode)
{
    mcycles_finish();
    mcycles_add(mode == 2 ? "7aaaa" : "7aa");
    if (interrupt_acknowledged) {
        interrupt_acknowledged = 0;
        t_done = mcycle[0] & M_LENGTH;
        mcycle_next = 1;
    }
}

/* A snapshot is made after this, before the next instruction */
static void instruction_end(void)
{
    if (!z80_resumed) {
        mcycles_finish();
        if (dma_request) {
            stray = STRAY_NONE;     /* the 8502 is next: not measured */
        }
        stray_end(z80_get_pc());
    }
}

/* What the Z80 sees at the end of an instruction */
static unsigned int pending_interrupts(interrupt_cpu_status_t *cpu_int_status, unsigned int pending)
{
    if (interrupt_acknowledged) {
        return pending | IK_IRQ;
    }
    /* an opcode that has been fetched is executed first; or the interrupt was too late
       (one from a new CIA is half a cycle, 1 T, later than irq_clk) */
    if (opcode_fetched || 2 * cpu_int_status->irq_clk + (c128cpusc_irq_is_late() ? 1 : 0) > z80_t_int - 2) {
        return pending & ~(unsigned int)IK_IRQ;
    }
    return pending;
}

/* The opcode may be older than the memory now */
static uint32_t fetched_opcode(uint32_t opcode)
{
    return opcode_fetched ? ((opcode & ~0xffU) | opcode_latch) : opcode;
}

/* The access functions are chosen after the clock has moved: the memory map may change */
#define LOAD_NOW(addr) ((uint32_t)(*_z80mem_read_tab_ptr[(addr) >> 8])((uint16_t)(addr)))

#define FETCH_OPCODE(o) ((o) = fetched_opcode(LOAD_NOW(z80_reg_pc)               \
                                              | (LOAD_NOW(z80_reg_pc + 1) << 8)  \
                                              | (LOAD_NOW(z80_reg_pc + 2) << 16) \
                                              | (LOAD_NOW(z80_reg_pc + 3) << 24)))

#undef LOAD
#define LOAD(addr) (mcycle_access(), LOAD_NOW(addr))
#undef STORE
#define STORE(addr, value)                                                                          \
    do {                                                                                            \
        uint8_t store_value = (uint8_t)(value);                                                     \
        mcycle_access();                                                                            \
        stray_end((uint16_t)(addr));                                                                \
        stray_begin((uint16_t)(addr), store_value, 0);                                              \
        (*_z80mem_write_tab_ptr[(uint16_t)(addr) >> 8])((uint16_t)(addr), store_value);             \
    } while (0)
#undef IN
#define IN(addr) (mcycle_access(), (io_read_tab[(addr) >> 8])((uint16_t)(addr)))
#undef OUT
#define OUT(addr, value) (mcycle_access(), stray_begin((uint16_t)(addr), (uint8_t)(value), 1), (io_write_tab[(addr) >> 8])((uint16_t)(addr), (uint8_t)(value)))

#define Z80_INSTRUCTION_START(opcode, mode) instruction_start(opcode, (mode) != INST_NONE)
#define Z80_INSTRUCTION_END() instruction_end()
#define Z80_INTERRUPT_START(im) interrupt_start(im)
#define SEEN_INTERRUPTS(pending) pending_interrupts(cpu_int_status, pending)
#else
#define SEEN_INTERRUPTS(pending) (pending)
#endif /* X128SC */

/* The instruction after loading a snapshot: they were done before it was saved */
static int skip_interrupts(void)
{
    int resumed = z80_resumed;

    z80_resumed = 0;
    return resumed;
}
#define Z80_PENDING_INTERRUPT(pending) (skip_interrupts() ? IK_NONE : SEEN_INTERRUPTS(pending))

/* ------------------------------------------------------------------------- */

#define Z80_IS_STOPPED() z80_stopped
#define Z80_SET_DMA_REQUEST(x) dma_request = x;
#define Z80_LOOP_COND !dma_request

/* As measured on a C128 */
#define Z80_LDAI_BUG 1
#define Z80_EI_NEXT 1
#define Z80_IM2_LOW_FIRST 1
#define Z80_IM2_BUS 0xff

#include "z80core.c"

#ifdef X128SC
static uint16_t z80_get_pc(void)
{
    return (uint16_t)z80_reg_pc;
}

/* The Z80's part of the way back to the 8502, after its write to $D505 */
static void z80_hand_over(interrupt_cpu_status_t *cpu_int_status, alarm_context_t *cpu_alarm_context)
{
    int stops = bus_taken() || !(z80_t & 1);

    z80_t_int = z80_t;
    while (maincpu_clk >= alarm_context_next_pending_clk(cpu_alarm_context)) {
        alarm_context_dispatch(cpu_alarm_context, maincpu_clk);
    }
    if (stops || halt) {
        /* nothing more */
    } else if (iff1 && (pending_interrupts(cpu_int_status, cpu_int_status->global_pending_int) & IK_IRQ)) {
        interrupt_acknowledged = 1;
        z80_t += 7;
    } else {
        /* it fetches one more opcode */
        opcode_latch = (uint8_t)LOAD_NOW(z80_reg_pc);
        mcycles_clear();
        instruction_start(opcode_latch | (LOAD_NOW(z80_reg_pc + 1) << 8), 0);
        opcode_fetched = mcycle[0] & M_LENGTH;
        z80_t += opcode_fetched;
    }
    mcycles_clear();
    bus_run_until(z80_t >> 1);
}
#endif

static void run_loop(interrupt_cpu_status_t *cpu_int_status, alarm_context_t *cpu_alarm_context)
{
    z80_running = 1;
    z80_maincpu_loop(cpu_int_status, cpu_alarm_context);
    z80_running = 0;
}

/* ------------------------------------------------------------------------- */

/* Snapshots. Both CPUs load and save them between two instructions; the registers
   are in z80_regs then. */

#ifdef X128SC
int z80_is_resumed(void)
{
    return z80_resumed;
}
#endif

int z80_snapshot_write(snapshot_module_t *m)
{
    if (0
        || SMW_B(m, (uint8_t)z80_running) < 0
        || SMW_W(m, z80_regs.reg_af) < 0
        || SMW_W(m, z80_regs.reg_bc) < 0
        || SMW_W(m, z80_regs.reg_de) < 0
        || SMW_W(m, z80_regs.reg_hl) < 0
        || SMW_W(m, z80_regs.reg_ix) < 0
        || SMW_W(m, z80_regs.reg_iy) < 0
        || SMW_W(m, z80_regs.reg_sp) < 0
        || SMW_W(m, z80_regs.reg_pc) < 0
        || SMW_B(m, z80_regs.reg_i) < 0
        || SMW_B(m, z80_regs.reg_r) < 0
        || SMW_W(m, z80_regs.reg_af2) < 0
        || SMW_W(m, z80_regs.reg_bc2) < 0
        || SMW_W(m, z80_regs.reg_de2) < 0
        || SMW_W(m, z80_regs.reg_hl2) < 0
        || SMW_W(m, reg_wz) < 0
        || SMW_B(m, iff1) < 0
        || SMW_B(m, (uint8_t)(iff2 | (iff2_in_flags << 1))) < 0
        || SMW_B(m, iff1_1) < 0
        || SMW_B(m, iff2_1) < 0
        || SMW_B(m, iff1_2) < 0
        || SMW_B(m, iff2_2) < 0
        || SMW_B(m, im_mode) < 0
        || SMW_B(m, (uint8_t)halt) < 0
        || SMW_B(m, (uint8_t)z80_half_cycle) < 0) {
        return -1;
    }
#ifdef X128SC
    if (0
        || SMW_BA(m, mcycle, sizeof mcycle) < 0
        || SMW_B(m, (uint8_t)mcycle_count) < 0
        || SMW_B(m, (uint8_t)mcycle_next) < 0
        || SMW_B(m, (uint8_t)mcycle_ending) < 0
        || SMW_B(m, (uint8_t)t_wanted) < 0
        || SMW_B(m, (uint8_t)t_done) < 0
        || SMW_CLOCK(m, z80_t) < 0
        || SMW_CLOCK(m, z80_t_int) < 0
        || SMW_CLOCK(m, z80_t_clk) < 0
        || SMW_B(m, (uint8_t)bus_ba_low) < 0
        || SMW_B(m, (uint8_t)bus_ba_was_low) < 0
        || SMW_B(m, (uint8_t)bus_ba_late) < 0
        || SMW_B(m, (uint8_t)fast_seen) < 0
        || SMW_CLOCK(m, fast_t) < 0
        || SMW_B(m, (uint8_t)opcode_fetched) < 0
        || SMW_B(m, opcode_latch) < 0
        || SMW_B(m, (uint8_t)interrupt_acknowledged) < 0) {
        return -1;
    }
#endif
    return 0;
}

int z80_snapshot_read(snapshot_module_t *m)
{
    int running, halted;

    if (0
        || SMR_B_INT(m, &running) < 0
        || SMR_W(m, &z80_regs.reg_af) < 0
        || SMR_W(m, &z80_regs.reg_bc) < 0
        || SMR_W(m, &z80_regs.reg_de) < 0
        || SMR_W(m, &z80_regs.reg_hl) < 0
        || SMR_W(m, &z80_regs.reg_ix) < 0
        || SMR_W(m, &z80_regs.reg_iy) < 0
        || SMR_W(m, &z80_regs.reg_sp) < 0
        || SMR_W(m, &z80_regs.reg_pc) < 0
        || SMR_B(m, &z80_regs.reg_i) < 0
        || SMR_B(m, &z80_regs.reg_r) < 0
        || SMR_W(m, &z80_regs.reg_af2) < 0
        || SMR_W(m, &z80_regs.reg_bc2) < 0
        || SMR_W(m, &z80_regs.reg_de2) < 0
        || SMR_W(m, &z80_regs.reg_hl2) < 0
        || SMR_W(m, &reg_wz) < 0
        || SMR_B(m, &iff1) < 0
        || SMR_B(m, &iff2) < 0
        || SMR_B(m, &iff1_1) < 0
        || SMR_B(m, &iff2_1) < 0
        || SMR_B(m, &iff1_2) < 0
        || SMR_B(m, &iff2_2) < 0
        || SMR_B(m, &im_mode) < 0
        || SMR_B_INT(m, &halted) < 0
        || SMR_B_INT(m, &z80_half_cycle) < 0) {
        return -1;
    }
    halt = halted;
    iff2_in_flags = iff2 >> 1;
    iff2 &= 1;
#ifdef X128SC
    if (0
        || SMR_BA(m, mcycle, sizeof mcycle) < 0
        || SMR_B_INT(m, &mcycle_count) < 0
        || SMR_B_INT(m, &mcycle_next) < 0
        || SMR_B_INT(m, &mcycle_ending) < 0
        || SMR_B_INT(m, &t_wanted) < 0
        || SMR_B_INT(m, &t_done) < 0
        || SMR_CLOCK(m, &z80_t) < 0
        || SMR_CLOCK(m, &z80_t_int) < 0
        || SMR_CLOCK(m, &z80_t_clk) < 0
        || SMR_B_INT(m, &bus_ba_low) < 0
        || SMR_B_INT(m, &bus_ba_was_low) < 0
        || SMR_B_INT(m, &bus_ba_late) < 0
        || SMR_B_INT(m, &fast_seen) < 0
        || SMR_CLOCK(m, &fast_t) < 0
        || SMR_B_INT(m, &opcode_fetched) < 0
        || SMR_B(m, &opcode_latch) < 0
        || SMR_B_INT(m, &interrupt_acknowledged) < 0) {
        return -1;
    }
#endif
    z80_stopped = z80_running && !running;
    z80_resumed = running && !z80_running;
    if (z80_running && running) {
        dma_request = 0;
    }
    return 0;
}

#if USE_MMU_TRANSLATE
void z80_resync_limits(void)
{
    z80_bank_base = z80mem_read_base(z80_reg_pc);
    z80_bank_limit = z80mem_read_limit(z80_reg_pc);
}
#endif

#ifdef X128SC
/* maincpu_clk is the 8502's next cycle, the one after its write; ba_low: BA in it.
   At the end it is so again, and BA is returned. */
int z80_mainloop_sc(interrupt_cpu_status_t *cpu_int_status, alarm_context_t *cpu_alarm_context, int ba_low)
{
    CLOCK t_int = z80_t_int;

    if (!z80_resumed) {
        mcycles_clear();
        bus_ba_low = ba_low;
        bus_ba_was_low = 0;
        bus_ba_late = 0;
        fast_seen = vicii.fastmode;
        fast_t = 0;
        z80_t_clk = maincpu_clk;
        z80_t = 2 * maincpu_clk + 3;
        mcycle_end();
        /* its last instruction ended before the 8502 had the bus */
        z80_t_int = t_int;
    }

    run_loop(cpu_int_status, cpu_alarm_context);
    if (z80_stopped) {
        z80_stopped = 0;
        return -1;
    }
    z80_hand_over(cpu_int_status, cpu_alarm_context);

    return bus_ba_low;
}
#else
void z80_mainloop(interrupt_cpu_status_t *cpu_int_status, alarm_context_t *cpu_alarm_context)
{
    /* Ensure Z80 starts on a full 1MHz cycle */
    if (z80_half_cycle && !z80_resumed) {
        CLK++;
        z80_half_cycle = 0;
    }
    run_loop(cpu_int_status, cpu_alarm_context);
    if (z80_stopped) {
        z80_stopped = 0;
        return;
    }
    /* Ensure Z80 ends on a full 1MHz cycle */
    if (z80_half_cycle) {
        CLK++;
        z80_half_cycle = 0;
    }
}
#endif
