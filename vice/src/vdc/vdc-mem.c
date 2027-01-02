/*
 * vdc-mem.c - Memory interface for the MOS 8563 (VDC) emulation.
 *
 * Written by
 *  Markus Brenner   <markus@brenner.de>
 *  Ettore Perazzoli <ettore@comm2000.it>
 *  Andreas Boose <viceteam@t-online.de>
 *  Errol Smith <strobey@users.sourceforge.net>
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
#include <string.h>

#include <stdio.h>
#include "lib.h"
#include "log.h"
#include "machine.h"
#include "maincpu.h"
#include "monitor.h"
#include "types.h"
#include "vdc-mem.h"
#include "vdc.h"
#include "vdctypes.h"
#include "vdc-draw.h"
#include "videoarch.h"
#include "vdc-resources.h"

/*#define REG_DEBUG*/

/* bitmask to set the unused bits in returned register values */
static const uint8_t regmask[38] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0xE0, 0x00, 0x00,
    0xFC, 0xE0, 0x80, 0xE0, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xE0,
    0x00, 0x00, 0x00, 0x00, 0x0f, 0xE0, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0xF0, 0x3F
};

/* ------------------------------------------------------------------------- */
/* The VDC's memory accesses, one per character clock ("slot"), measured on a
   real PAL C128 (8563 R8/R9). Every line begins (where the vertical blank bit
   of $D600 changes, too) with the slots of the display, R1 of them, in the
   border they are free. Then come R36 refresh slots, and in the border one lost
   slot. On the first line of a row the VDC begins to fetch the characters and
   then the attributes of the next row: that takes all slots the display leaves,
   except for 1 slot at the beginning and 2 at the end of the free part of each
   line, which are lost, until it is ready. (The first row of the picture is
   fetched in the first border line below it, there the display's slots are
   free.) What is left is for the CPU: 1 slot for a byte read or written through
   R31 (a write to R19 reads one as well) and for every byte of a fill, 2 for
   every byte of a copy. Until that is done $D600 bit 7 is 0. A fill or copy
   can't use the slot right after a fetch.

   R1, R25, R27 and R36 count at once, also in the middle of a line. The end of
   the display part and of a fetch is where a counter equals R1: if R1 gets
   smaller than the counter, the display part takes the whole line, and the
   fetch goes on until its counter has wrapped. With R27 the first fetch of a
   row takes some slots more.

   What the CPU gets from R31 was read in advance: after a write to R19, and
   after every access to R31 from the next address. An access through R31 or R19
   while the last one still waits for its slot doesn't get its own. The same
   again (two writes, two reads) counts as one, two different ones only read in
   advance. In a fill such a slot is one byte less. A fill or copy ends when the
   number of bytes done is R30. (Not emulated: what an access to R31 or R19 does
   to a running copy. Here the copy is finished before it.) */

#define SLOT_NOT_READY  0x7fffffff
#define SLOT_LONG_AGO   (-1000)

#define CPU_NOTHING     0
#define CPU_AHEAD       1       /* read in advance */
#define CPU_READ        2       /* R31 was read: next address, read in advance */
#define CPU_WRITE       3       /* R31 was written */
#define CPU_BLOCK       4       /* fill or copy */

#define SLOT_LATENCY    5       /* ready so many slots after the last one began */
#define COPY_BYTES      3       /* bytes of a copy that are on their way to the CPU */
#define COPY_TIED       2
#define COPY_HIT_DELAY  1       /* an access disturbs a copy not before so many slots after the next one */
#define BORDER_FETCH_FROM 3     /* below the picture a line's first slot for fetches */
#define SLOT_PHASE      29491   /* the slots begin 0.45 slots after the line (in 1/65536) */

/* The VDC's column counter, which is compared with R1, R34 and R35, is so many slots ahead (in 1/65536) */
#define COLUMN_LEAD     199885  /* 3.05 */

/* It is decided so many slots (in 1/65536) after the beginning of a line if it is the last one of its row */
#define ROW_END_AT      (5 * 65536 / 2)

/* Until here (1.6 slots, in 1/65536) attributes that are switched on again are still fetched for the next row */
#define FETCH_ASKED_AT  104858

/* From here on the number of the next line is compared with R9 (3.4 slots, in 1/65536) */
#define ROW_COMPARE_FROM 222822

/* When the column counter didn't meet R1 in a line, the counter for the row buffers has gone on by so much when the next
   line begins (it goes back to 0 where the fetches end, that is before the end of the line) */
#define SHIFT           2

static struct {
    CLOCK line_clk;             /* the line began here... */
    unsigned int line_frac;     /* ... and so many 1/65536 cycles later */
    unsigned int per_cycle;     /* slots per cycle, * 65536 */
    int total;                  /* slots in this line */
    int display;                /* display slots in this line */
    int refresh_from;           /* first refresh slot */
    int free_from;              /* first slot after display and refresh */
    int again_from;             /* the column counter meets R1 once more in this line: refresh slots from here on, too. -1: no */
    int shift;                  /* it didn't in the last line: the buffer's counter begins at SHIFT */
    int fetch_shift;            /* the same for the buffer that is being filled: each has a counter of its own */
    int in_border;
    int slot;                   /* next slot to give away */
    int fetch_wanted[2];        /* characters, attributes of the next row */
    int asked;                  /* the next row is to be fetched from this line on */
    int new_row;                /* this line asked for a fetch, which hasn't begun */
    int fetch;                  /* what is being fetched: 0, 1, -1: nothing */
    int fetch_count;            /* (a fetch that is stopped leaves it as it is: the next one is so much shorter) */
    int fetch_end;              /* slot of this line where a fetch got its last byte, -1: none */
    int fetch_end_which;        /* characters (0) or attributes (1) */
    int refreshed;              /* this line's refresh is the second one */
    int skip_noted;             /* R27 wasn't 0 where the display part of this line ended: one slot is lost */
    int skip_which;             /* what was fetched, but R27 isn't added yet, -1: nothing */
    int skip_slot;              /* when it is, SLOT_NOT_READY: not known yet */
    int fetch_tail;             /* 1: this is the slot after a fetch */
    int cpu;                    /* what waits for a slot: CPU_... */
    int block_lost;             /* fill: the next slot is lost */
    int block_write;            /* copy: a byte is read and has to be written. COPY_TIED: see copy_slot() */
    int copy_hit;               /* copy: an access of the CPU that disturbs it (CPU_...) */
    int copy_hit_from;          /* the first slot where it does */
    int copy_and;               /* copy: the next source address is disturbed */
    int copy_read_slot;         /* copy: the last slot that read a byte */
    int copy_slots[COPY_BYTES]; /* copy: the last bytes read, newest first: when they arrive, */
    uint8_t copy_bytes[COPY_BYTES];     /* what */
    uint8_t block_count;        /* bytes done */
    uint8_t read_ahead;         /* what a read of R31 gets */
    uint8_t read_next;          /* the same from slot `read_slot' on */
    int read_slot;              /* -1: nothing on its way */
    int first_slot;             /* the first slot the CPU's access could get */
    int ready_before;           /* `ready' before that access */
    int ready;                  /* $D600 bit 7 is set from this slot on */
} slots;

/* The address in R18/R19 or R32/R33, and the next one into the registers */
static uint16_t next_address(int reg, int step)
{
    uint16_t address = (uint16_t)((vdc.regs[reg] << 8) | vdc.regs[reg + 1]);
    uint16_t next = (uint16_t)(address + step);

    vdc.regs[reg] = (uint8_t)(next >> 8);
    vdc.regs[reg + 1] = (uint8_t)next;
    return address;
}

/* The byte a read of R31 gets, at slot `position' (in 1/65536) */
static void read_ahead_update(int position)
{
    int i;

    if (slots.read_slot >= 0 && position >= slots.read_slot * 65536) {
        slots.read_ahead = slots.read_next;
        slots.read_slot = -1;
    }
    for (i = 0; i < COPY_BYTES; i++) {
        if (slots.copy_slots[i] != SLOT_NOT_READY && position >= slots.copy_slots[i] * 65536) {
            slots.read_ahead = slots.copy_bytes[i];
            for (; i < COPY_BYTES; i++) {
                slots.copy_slots[i] = SLOT_NOT_READY;
            }
        }
    }
}

/* Slot `s' reads a byte for the CPU, which arrives later */
static void read_in_advance(uint16_t address, int s)
{
    read_ahead_update(s * 65536);
    slots.read_next = vdc_ram_read(address);
    slots.read_slot = s + SLOT_LATENCY;
}

/* No bytes of a copy are on their way to the CPU */
static void copy_forget(void)
{
    int i;

    for (i = 0; i < COPY_BYTES; i++) {
        slots.copy_slots[i] = SLOT_NOT_READY;
    }
}

/* A copy has read `value' in slot `s' */
static void copy_got(uint8_t value, int s)
{
    int i;

    read_ahead_update(s * 65536);
    for (i = COPY_BYTES - 1; i > 0; i--) {
        slots.copy_slots[i] = slots.copy_slots[i - 1];
        slots.copy_bytes[i] = slots.copy_bytes[i - 1];
    }
    slots.copy_slots[0] = s + SLOT_LATENCY;
    slots.copy_read_slot = s;
    slots.copy_bytes[0] = vdc.regs[31] = value;
}

/* A copy gets slot `s': it reads and writes in turn. Returns 1 if a byte is done.
   An access to R31, or a write to R19, while the copy runs puts both addresses on the VDC's address bus at once,
   which gives source AND target (measured on an 8563):
   - when the copy would read: the access is done at that address, and both addresses go on from there together.
     The rest of the copy copies bytes to themselves. After a write to R19 only the source address is changed.
   - when it would write: it does so, but the next source address is source AND target. After a write to R19
     the target address doesn't step on, so the next byte overwrites this one. */
static int copy_slot(int s)
{
    int hit = CPU_NOTHING;
    uint16_t address;

    if (slots.copy_hit && s >= slots.copy_hit_from) {
        hit = slots.copy_hit;
        slots.copy_hit = CPU_NOTHING;
    }
    if (slots.block_write) {
        vdc_ram_store(next_address(18, (hit == CPU_AHEAD) ? 0 : 1), vdc.regs[31]);
        if (slots.block_write == COPY_TIED) {
            vdc.regs[32] = vdc.regs[18];
            vdc.regs[33] = vdc.regs[19];
        }
        slots.block_write = 0;
        slots.copy_and = (hit == CPU_READ || hit == CPU_WRITE);
        return 1;
    }
    if (slots.copy_and || hit != CPU_NOTHING) {
        vdc.regs[32] &= vdc.regs[18];
        vdc.regs[33] &= vdc.regs[19];
        slots.copy_and = 0;
    }
    address = next_address(32, 1);
    if (hit == CPU_READ || hit == CPU_WRITE) {
        if (hit == CPU_WRITE) {
            vdc_ram_store(address, vdc.regs[31]);
        } else {
            copy_got(vdc_ram_read(address), s);
        }
        vdc.regs[18] = vdc.regs[32];
        vdc.regs[19] = vdc.regs[33];
        slots.block_write = COPY_TIED;
        return 1;
    }
    copy_got(vdc_ram_read(address), s);
    slots.block_write = 1;
    return 0;
}

/* The CPU's access, fill or copy gets slot `s'. Returns 1 if it is done */
static int cpu_slot(int s)
{
    switch (slots.cpu) {
        case CPU_WRITE:
            vdc_ram_store(next_address(18, 1), vdc.regs[31]);
            break;
        case CPU_READ:
            next_address(18, 1);
            break;
        case CPU_BLOCK:
            if (slots.block_lost) {
                slots.block_lost = 0;
                read_in_advance(next_address(18, 0), s);
            } else if (slots.block_write || (vdc.regs[24] & 0x80)) {
                if (!copy_slot(s)) {
                    return 0;
                }
            } else {
                vdc_ram_store(next_address(18, 1), vdc.regs[31]);
            }
            if (++slots.block_count != vdc.regs[30]) {
                return 0;
            }
            slots.cpu = CPU_NOTHING;
            return 1;
        default:
            break;
    }
    read_in_advance(next_address(18, 0), s);
    slots.cpu = CPU_NOTHING;
    return 1;
}

/* R27 is added to the address after each fetch, of characters or attributes (measured on an 8563, with another value in
   every line):
   - While a row is being fetched, every line loses one slot for fetches if R27 isn't 0 where the column counter meets R1.
     (With 80 characters and rows of 8 lines that is 3 slots before the characters are ready.)
   - The value is what R27 is right after the last byte.
   - If it is 0, nothing is done. If not, that takes the place of the last step of the address, and the counter of the
     next fetch (the attributes, or the next row) begins one lower: it gets one byte more, which isn't seen, and its
     address goes one further. With R27 always the same, each row is R1 + R27 further.
   `now': it is so late */
static void slots_skip(int now)
{
    if (slots.skip_which >= 0 && slots.skip_slot != SLOT_NOT_READY && slots.skip_slot <= now) {
        if (vdc.skip_after_line) {
            vdc_fetch_ends(slots.skip_which, vdc.skip_after_line - 1);
            slots.fetch_count = (slots.fetch_count - 1) & 0xff;
        }
        slots.skip_which = -1;
        slots.skip_slot = SLOT_NOT_READY;
    }
}

/* The mode doesn't need this fetch */
static void slots_no_fetch(int which)
{
    slots.fetch_wanted[which] = 0;
    if (slots.fetch == which) {
        slots.fetch = -1;
    }
}

/* Give away the slots of this line up to (not including) `end' */
static void slots_run(int end)
{
    int s;
    int single;

    if (end > slots.total) {
        end = slots.total;
    }
    for (s = slots.slot; s < end; s++) {
        if (!slots.cpu && slots.fetch < 0 && !slots.fetch_wanted[0] && !slots.fetch_wanted[1] && slots.again_from < 0) {
            slots.fetch_tail = 0;
            s = end;
            break;
        }
        /* attributes switched off for a moment are not fetched for this row, not even if that was during the display */
        if (!(vdc.regs[25] & 0x40)) {
            slots_no_fetch(1);
        }
        if (s < slots.display) {
            s = ((slots.display < end) ? slots.display : end) - 1;
            continue;
        }
        if (s == slots.again_from) {
            slots.refresh_from = s;
            slots.free_from = s + (vdc.regs[36] & 0x0f);
            slots.again_from = -1;
            slots.refreshed = 1;
        }
        if (s == slots.refresh_from && vdc.skip_after_line && (slots.fetch_wanted[0] || slots.fetch_wanted[1])
            && !(slots.in_border && slots.free_from == slots.refresh_from + 1)) {
            slots.skip_noted = 1;
        }
        if (s >= slots.refresh_from && s < slots.free_from
            && !(((slots.in_border && s <= slots.refresh_from + slots.skip_noted) || (slots.refreshed && s == slots.refresh_from))
                 && (slots.fetch >= 0 || slots.fetch_wanted[0] || slots.fetch_wanted[1]))) {
            /* (a fetch gets the slot before the refresh in the border, and one more if R27 is used: the refresh is later then.
               Also before the second refresh of a line) */
            continue;
        }
        /* text needs characters, attributes can be off */
        if (vdc.regs[25] & 0x80) {
            slots_no_fetch(0);
        }
        if (slots.skip_noted && s > slots.free_from - slots.in_border && s < slots.total - 2
            && (slots.fetch >= 0 || slots.fetch_wanted[0] || slots.fetch_wanted[1])) {
            slots.skip_noted = 0;
            continue;
        }
        /* the attributes right behind the characters already need one more, see above */
        slots_skip(s);
        if (slots.fetch < 0 && (slots.fetch_wanted[0] || slots.fetch_wanted[1])
            && !(slots.new_row && !slots.in_border && s == slots.free_from && slots.cpu == CPU_BLOCK
                 && (slots.block_count || slots.block_write))) {
            /* (a fill or copy that is running already gets the first free slot of a row, one that was only asked for doesn't) */
            slots.fetch = slots.fetch_wanted[0] ? 0 : 1;
            slots.new_row = 0;
            vdc_fetch_begins(slots.fetch, slots.fetch_shift);
        }
        if (slots.fetch >= 0) {
            if ((slots.in_border ? s >= BORDER_FETCH_FROM : (s > slots.free_from || (slots.refreshed && s == slots.refresh_from)))
                && s < slots.total - 2) {
                vdc_fetch_one(slots.fetch);
                slots.fetch_count = (slots.fetch_count + 1) & 0xff;
                if (slots.fetch_count == vdc.regs[1]) {
                    slots.fetch_end = s;
                    slots.fetch_end_which = slots.fetch;
                    slots_skip(s);
                    slots.skip_which = slots.fetch;
                    slots.skip_slot = s + 1;
                    slots.fetch_wanted[slots.fetch] = 0;
                    slots.fetch = -1;
                    slots.fetch_count = 0;
                    slots.fetch_tail = !(slots.fetch_wanted[0] || slots.fetch_wanted[1]);
                }
            }
        } else if (slots.fetch_tail && slots.cpu == CPU_BLOCK) {
            slots.fetch_tail = 0;
        } else if (slots.cpu) {
            slots.fetch_tail = 0;
            single = (slots.cpu != CPU_BLOCK);
            if (cpu_slot(s)) {
                /* a byte that gets its slot at once is never seen as busy */
                slots.ready = (single && s == slots.first_slot) ? slots.ready_before : s + SLOT_LATENCY;
            }
        }
    }
    if (s > slots.slot) {
        slots.slot = s;
    }
}

/* Where in the line is the VDC at `clk'? In 1/65536 slots */
static int slots_position(CLOCK clk)
{
    int64_t cycles = ((int64_t)(clk - slots.line_clk) << 16) - slots.line_frac;

    return (int)((cycles * slots.per_cycle) >> 16) - SLOT_PHASE;
}

/* Do what is due until now */
static void slots_update(void)
{
    if (slots.cpu) {
        slots_run((slots_position(maincpu_clk) + 0xffff) >> 16);
    }
}

/* R1 or R36 gets a new value: the rest of this line */
static void slots_new_width(int reg, int value)
{
    int now = slots.slot;

    if (reg == 1 && !slots.in_border) {
        now = (slots_position(maincpu_clk) + COLUMN_LEAD + 0xffff) >> 16;
    }
    if (reg == 1 && now <= slots.refresh_from) {
        if (slots.in_border) {
            slots.refresh_from = (value > now) ? value : now;
        } else {
            slots.display = slots.refresh_from = (value >= now) ? value : slots.total;
        }
        slots.free_from = slots.refresh_from + (vdc.regs[36] & 0x0f) + slots.in_border;
    } else if (reg == 1 && !slots.in_border) {
        slots.again_from = (value >= now && value < slots.total) ? value : -1;
    } else if (reg == 36 && !slots.in_border && now > slots.refresh_from && now < slots.free_from - 1) {
        /* the refresh ends when its counter (4 bits) is the same as R36, and it can miss that. It never is with 0 */
        slots.free_from = (value & 0x0f) ? slots.refresh_from + (value & 0x0f) : slots.total;
        while (slots.free_from < now) {
            slots.free_from += 16;
        }
    } else if (reg == 36 && now < slots.free_from) {
        slots.free_from = slots.refresh_from + (value & 0x0f) + slots.in_border;
        if (slots.free_from < now) {
            slots.free_from = now;
        }
    }
}

/* Do what the CPU waits for, without waiting for slots */
void vdc_slots_finish(void)
{
    while (slots.cpu) {
        if (cpu_slot(slots.slot)) {
            slots.ready = -1;
        }
    }
    read_ahead_update(SLOT_NOT_READY);
}

/* The CPU asks for `what'. The old request is done as far as it is due */
static void slots_request(int what)
{
    slots_run((slots_position(maincpu_clk) + 0xffff) >> 16);

    if (what == CPU_BLOCK) {
        if (slots.cpu != CPU_BLOCK) {
            slots.block_lost = (slots.cpu != CPU_NOTHING);
            slots.block_write = 0;
            slots.block_count = 0;
            slots.copy_hit = CPU_NOTHING;
            slots.copy_and = 0;
            slots.copy_read_slot = SLOT_LONG_AGO;
            slots.cpu = CPU_BLOCK;
        }
    } else if (slots.cpu == CPU_BLOCK && (vdc.regs[24] & 0x80)) {
        slots.copy_hit = what;
        slots.copy_hit_from = slots.slot + COPY_HIT_DELAY;
    } else if (slots.cpu == CPU_BLOCK) {
        slots.block_lost = 1;
    } else if (slots.cpu == CPU_NOTHING || slots.cpu == what) {
        slots.cpu = what;
    } else {
        slots.cpu = CPU_AHEAD;
    }
    if (slots.ready != SLOT_NOT_READY) {
        slots.ready_before = slots.ready;
        slots.first_slot = slots.slot;
    } else {
        slots.first_slot = -1;
    }
    slots.ready = SLOT_NOT_READY;
}

static int slots_ready(void)
{
    int position;

    if (!slots.cpu && slots.ready < 0) {
        return 1;
    }
    position = slots_position(maincpu_clk);
    slots_run(position >> 16);
    return !slots.cpu && position >= slots.ready * 65536;
}

/* The line is over */
void vdc_slots_line_ends(void)
{
    slots_run(slots.total);
}

/* How many characters does this line show? */
unsigned int vdc_slots_display_width(void)
{
    return slots.in_border ? vdc.regs[1] : (unsigned int)slots.display;
}

int vdc_slots_cancel_fetches(void)
{
    int count;

    slots_run(slots.total);
    slots_skip(slots.total);
    count = (slots.fetch_count == 0xff) ? -1 : slots.fetch_count;
    slots.fetch_wanted[0] = slots.fetch_wanted[1] = 0;
    slots.fetch = -1;
    slots.fetch_count = vdc.skip_after_line ? 0xff : 0;
    slots.skip_which = -1;
    slots.skip_slot = SLOT_NOT_READY;
    slots.skip_noted = 0;
    slots.fetch_end = -1;
    return count;
}

/* R34 and R35 switch the picture on and off, border and all: on where the VDC's column counter equals R34, off (black)
   where it equals R35. That lasts until the next switch, over the end of the line, and only the value a register has
   when the counter gets there counts (measured on an 8563) */
#define ADDRESS_LEAD    3       /* a fetch takes its start address so many slots after it began */

#define COLUMN_PIXELS   55      /* that is so many 1/8 characters left of the text's column with the same number */
#define SWITCHES        16

static struct {
    int column;                 /* the next column to compare */
    int black;                  /* now */
    int black_at_left;          /* at the left end of this line */
    int count;
    int x[SWITCHES];            /* the switches in this line ... */
    int to_black[SWITCHES];
} blanking;

static void blanking_switch(int column, int to_black)
{
    if (blanking.black != to_black && blanking.count < SWITCHES) {
        blanking.black = to_black;
        blanking.x[blanking.count] = (int)vdc.iborder_width + (column * 8 - COLUMN_PIXELS) * (int)vdc.charwidth / 8;
        blanking.to_black[blanking.count++] = to_black;
    }
}

/* Compare up to (not including) column `end' */
static void blanking_run(int end)
{
    int on = vdc.regs[34], off = vdc.regs[35];
    int from = blanking.column;

    if (end <= from) {
        return;
    }
    blanking.column = end;
    if (on >= from && on < end && on <= off) {
        blanking_switch(on, 0);
    }
    if (off >= from && off < end) {
        blanking_switch(off, 1);
    }
    if (on >= from && on < end && on > off) {
        blanking_switch(on, 0);
    }
}

/* The black parts of the line that is over, `width' pixels wide. Returns how many there are (at most VDC_BLACK_SPANS) */
int vdc_slots_black(int *from, int *to, int width)
{
    int line = slots.total * (int)vdc.charwidth;
    int black = blanking.black_at_left;
    int start = 0, spans = 0, kept = 0, i;

    blanking_run(slots.total);
    for (i = 0; i < blanking.count; i++) {
        int x = blanking.x[i];

        if (x >= line) {
            /* that is in the next line already */
            blanking.x[kept] = x - line;
            blanking.to_black[kept++] = blanking.to_black[i];
            continue;
        }
        if (x < 0) {
            x = 0;
        } else if (x > width) {
            x = width;
        }
        if (black && !blanking.to_black[i] && x > start && spans < VDC_BLACK_SPANS - 1) {
            from[spans] = start;
            to[spans++] = x;
        }
        black = blanking.to_black[i];
        start = x;
    }
    if (black && start < width) {
        from[spans] = start;
        to[spans++] = width;
    }
    blanking.black_at_left = black;
    blanking.count = kept;
    blanking.column = 0;
    return spans;
}

/* A new raster line begins at `clk' + `frac' / 65536. `row_begins': it is the first one of a row, `fetch': the next
   row is to be fetched */
void vdc_slots_new_line(CLOCK clk, unsigned int frac, int row_begins, int fetch)
{
    int refresh = vdc.regs[36] & 0x0f;
    unsigned int per_line = vdc.xsync_increment ? vdc.xsync_increment : 1;
    int i;

    slots_run(slots.total);
    slots_skip(slots.total - 1);
    if (slots.skip_slot != SLOT_NOT_READY) {
        slots.skip_slot -= slots.total;
    }
    if (slots.ready != SLOT_NOT_READY) {
        slots.ready = (slots.ready >= slots.total) ? slots.ready - slots.total : -1;
    }
    if (slots.read_slot >= slots.total) {
        slots.read_slot -= slots.total;
    } else {
        read_ahead_update(slots.total * 65536);
    }
    for (i = 0; i < COPY_BYTES; i++) {
        if (slots.copy_slots[i] != SLOT_NOT_READY) {
            slots.copy_slots[i] -= slots.total;
        }
    }
    slots.copy_read_slot = (slots.copy_read_slot == slots.total - 1) ? -1 : SLOT_LONG_AGO;
    slots.copy_hit_from = (slots.copy_hit_from > slots.total) ? slots.copy_hit_from - slots.total : 0;
    slots.first_slot = -1;
    slots.new_row = 0;
    slots.asked = fetch && vdc.regs[1] && vdc.regs[1] < vdc.xchars_total;
    slots.again_from = -1;
    slots.shift = (!slots.in_border && slots.display >= slots.total) ? SHIFT : 0;
    /* the buffers change places when a row begins */
    vdc.buffer_shift = row_begins ? 0 : slots.shift;
    vdc.attr_shift = vdc.buffer_shift;
    if (row_begins || !slots.shift || !(vdc.display_enable && vdc.draw_active)) {
        slots.fetch_shift = slots.shift;
    }
    if (row_begins) {
        /* The buffers change places. A byte needs two more slots until it is in its buffer: what is still on its way doesn't
           get into this one any more, which keeps what was there before. And the counter of the buffer still runs: the
           line shows it from there on. Each buffer has its own counter: the other one begins at 0. */
        int which = slots.fetch;
        int late = SHIFT;

        if (which < 0 || slots.fetch_end == slots.total - 3) {
            /* not in the middle of a fetch: did one just end? */
            which = slots.fetch_end_which;
            late = (slots.fetch_end < 0) ? 0 : slots.fetch_end - (slots.total - 3 - SHIFT);
        }
        if (late > 0) {
            vdc_fetch_too_late(late);
            if (which == 1) {
                vdc.attr_shift = late;
            } else {
                vdc.buffer_shift = late;
            }
        }
        if (fetch && slots.fetch == 1 && !(vdc.regs[25] & 0x80)) {
            /* the attributes aren't ready, but the next characters are wanted: these come at once, and the counter goes on
               from where it was, so that there are fewer of them. The attributes go on behind them. */
            slots.fetch = 0;
            slots.fetch_wanted[0] = 1;
            vdc_fetch_begins(0, 0);
        } else if (slots.fetch >= 0) {
            /* the rest goes to the other buffer, from its beginning on */
            vdc_fetch_other_buffer(slots.fetch);
        }
    }
    slots.fetch_end = -1;
    slots.skip_noted = 0;
    slots.refreshed = 0;
    slots.slot = 0;
    slots.line_clk = clk;
    slots.line_frac = frac;
    slots.total = vdc.xchars_total;
    slots.per_cycle = (unsigned int)(((uint64_t)slots.total << 32) / per_line);
    slots.in_border = !(vdc.display_enable && vdc.draw_active);
    slots.display = slots.in_border ? 0 : vdc.regs[1];
    slots.refresh_from = vdc.regs[1];
    slots.free_from = vdc.regs[1] + refresh + slots.in_border;

    if (vdc.regs[1] >= slots.total) {
        /* the line ends before the counter gets to R1: no display, refresh or fetch at all */
        slots.in_border = 1;
        slots.display = 0;
        slots.refresh_from = slots.free_from = slots.total;
        slots.fetch_wanted[0] = slots.fetch_wanted[1] = 0;
        slots.fetch = -1;
    } else if (fetch) {
        /* get the next one */
        if (vdc.regs[1]) {
            slots.new_row = !(slots.fetch_wanted[0] || slots.fetch_wanted[1]);
            slots.fetch_wanted[0] |= !(vdc.regs[25] & 0x80);
            slots.fetch_wanted[1] |= !!(vdc.regs[25] & 0x40);
        }
    }
}

void vdc_slots_reset(void)
{
    memset(&slots, 0, sizeof(slots));
    slots.fetch = -1;
    slots.skip_slot = SLOT_NOT_READY;
    slots.skip_which = -1;
    slots.again_from = -1;
    slots.ready = -1;
    slots.line_clk = maincpu_clk;
    slots.read_ahead = vdc_ram_read((uint16_t)((vdc.regs[18] << 8) | vdc.regs[19]));
    slots.read_slot = -1;
    slots.first_slot = -1;
    slots.copy_read_slot = SLOT_LONG_AGO;
    copy_forget();
}

/* 1 if the frame is over so many lines after the current one */
static int slots_frame_end(int lines)
{
    unsigned int y = vdc.row_counter_y + lines * (1 + vdc.interlaced);
    unsigned int extra = vdc.regs[5] & 0x1f;

    if (vdc.vert_fine_adj == 1) {
        return y >= extra;
    }
    return vdc.vert_fine_adj == 0
           && vdc.row_counter + (y > (vdc.regs[9] & 0x1fu) ? 1 : 0) > vdc.regs[4]
           && (!extra || extra == (vdc.regs[9] & 0x1fu));
}

/* The light pen line (CIA 1 port B, bit 4). The VDC takes its position when it
   goes high again: the VIC-II does so when it goes low. */
void vdc_set_light_pen(CLOCK clk, int low)
{
    int column, line, lines = 1;
    uint8_t row;
    unsigned int y;

    if (vdc.light_pen.line_low && !low) {
        machine_handle_pending_alarms(0);
        /* the VDC's columns begin 3.55 slots before those of the line here */
        column = (slots_position(clk) + 4 * 65536) >> 16;
        if (column >= slots.total) {
            column -= slots.total;
            lines++;
        }
        row = vdc.pen_row;
        y = vdc.pen_row_y;
        for (line = 1; line <= lines; line++) {
            if (slots_frame_end(line) && !(line > 1 && slots_frame_end(line - 1))) {
                vdc_pen_row_start(&row, &y);
            } else {
                vdc_pen_row_next(&row, &y);
            }
        }
        vdc.regs[16] = row;
        vdc.regs[17] = (uint8_t)column;
        vdc.light_pen.triggered = 1;
    }
    vdc.light_pen.line_low = low;
}

/* ------------------------------------------------------------------------- */

/* (re)calculate the width of each vdc character in pixels */
static void vdc_calculate_charwidth(void)
{
    if(vdc.regs[25] & 0x10) { /* double pixel a.k.a 40column mode */
        vdc.charwidth = 2 * (vdc.regs[22] >> 4);
    } else { /* 80 column mode */
        vdc.charwidth = 1 + (vdc.regs[22] >> 4);
    }
}


/* What a register written now changes in the text begins with the character of this many slots before the slot of the
   write (in 1/65536; the slots are counted from the fetches of the next characters). Measured in the picture of a real
   C128's 80 column output (8563) */
#define SHOW_LEAD   255590      /* 3.9 slots */
#define BITMAP_LEAD 124518      /* 1.9: here the counter begins to count the bitmap's bytes ... */
#define TEXT_LEAD   222822      /* 3.4: ... and here it stops */

/* Register `reg' changes the picture from here on: see vdc_line_changed() */
static void picture_changed(int reg, uint8_t old)
{
    int column = (slots_position(maincpu_clk) - SHOW_LEAD + 0xffff) >> 16;
    int x = (int)vdc.border_width + column * (int)vdc.charwidth;

    if (reg == 25 && ((vdc.regs[25] ^ old) & 0x80)) {
        /* the addresses are ahead of what is on the screen */
        vdc_bitmap_changed((slots_position(maincpu_clk) - ((vdc.regs[25] & 0x80) ? BITMAP_LEAD : TEXT_LEAD) + 0xffff) >> 16);
    }
    vdc_line_changed(x, x - slots.total * (int)vdc.charwidth, reg, old);
}

/* VDC interface functions. */

/* Store a value in a VDC register. */
void vdc_store(uint16_t addr, uint8_t value)
{
    uint8_t oldval;

    /* WARNING: assumes `maincpu_rmw_flag' is 0 or 1.  */
    machine_handle_pending_alarms(maincpu_rmw_flag + 1);

    /* $d600 sets the internal VDC register pointer */
    if ((addr & 1) == 0) {  /* writing to $d600   */
#ifdef REG_DEBUG
        /*log_message(vdc.log, "STORE $D600 %02x", value);*/
#endif
        vdc.update_reg = value & 0x3f;
        /* VDC ignores values of top 2 bits */
        return;
    }

    /* otherwise we are writing to $d601
    save the old register value in case we need it for reference */
    if (vdc.update_reg == 1 || vdc.update_reg == 25 || vdc.update_reg == 27 || vdc.update_reg == 36) {
        slots_run((slots_position(maincpu_clk) + 0xffff) >> 16);
        slots_new_width(vdc.update_reg, value);
        if (vdc.update_reg == 25 && slots.fetch >= 0 && ((slots.fetch == 0) ? (value & 0x80) : !(value & 0x40))) {
            /* the mode doesn't need the fetch that is running */
            slots_no_fetch(slots.fetch);
        }
    } else {
        slots_update();
    }
    if (vdc.update_reg == 12 || vdc.update_reg == 13 || vdc.update_reg == 20 || vdc.update_reg == 21) {
        /* has the fetch that takes this address begun? */
        slots_run(((slots_position(maincpu_clk) + 0xffff) >> 16) - ADDRESS_LEAD);
    } else if (vdc.update_reg == 34 || vdc.update_reg == 35) {
        blanking_run((slots_position(maincpu_clk) + COLUMN_LEAD + 0xffff) >> 16);
    }
    oldval = vdc.regs[vdc.update_reg];

    /* $d601 sets the vdc register indexed by the update register pointer */
    vdc.regs[vdc.update_reg] = value;

#ifdef REG_DEBUG
    switch (vdc.update_reg) {
        case 10:
        case 11:
        case 14:
        case 15:
        case 16:
        case 17:
        case 18:
        case 19:
        case 28:
        case 29:
        case 30:
        case 31:
        case 32:
        case 33:
        case 36:
        case 37:
            break;
        default:
            log_message(vdc.log, "REG %02i VAL %02x CRL:%03x BH:%03x 0:%02X 1:%02X 2:%02X 3:%02X 4:%02X 5:%02i 6:%02X 7:%02X 8:%01i 9:%02i 12:%02X 13:%02X 20:%02X 21:%02X 22:%02X 23:%02i 24:%02X 25:%02X 26:%02X 27:%02X 34:%02X 35:%02X",
                        vdc.update_reg, value,
                        vdc.raster.current_line, vdc.border_height,
                        vdc.regs[0], vdc.regs[1], vdc.regs[2], vdc.regs[3],
                        vdc.regs[4], (vdc.regs[5] & 0x1f), vdc.regs[6], vdc.regs[7],
                        vdc.regs[8] & 0x03, vdc.regs[9] & 0x1f, /* vdc.regs[10] & 0x7f, vdc.regs[11] & 0x1f,  */
                        vdc.regs[12], vdc.regs[13], /* vdc.regs[14], vdc.regs[15], */
                        /* 16, 17, 18, 19 */
                        vdc.regs[20], vdc.regs[21], vdc.regs[22], vdc.regs[23] & 0x1f,
                        vdc.regs[24], vdc.regs[25], vdc.regs[26], vdc.regs[27],
                        vdc.regs[34], vdc.regs[35]
                        );
            break;
    }

    log_message(vdc.log, "REG %02i VAL %02x", vdc.update_reg, value);
#endif

    switch (vdc.update_reg) {
        case 0:                 /* R00  Horizontal total (characters + 1) */
            if (vdc.regs[0] != oldval) {
                vdc.xchars_total = vdc.regs[0] + 1;
                vdc_calculate_xsync();
                vdc.update_geometry = 1;
            }
#ifdef REG_DEBUG
            log_message(vdc.log, "REG 0 Horizontal Total:%02x", vdc.xchars_total);
#endif
            break;
        case 1:                 /* R01  Horizontal characters displayed */
            if (vdc.regs[1] != oldval) {
                if (vdc.regs[1] >= 8 && vdc.regs[1] <= VDC_SCREEN_MAX_TEXTCOLS) {
                    if (vdc.screen_text_cols != vdc.regs[1]) {
                        vdc.update_geometry = 1;
                    }
                }
            }
#ifdef REG_DEBUG
            log_message(vdc.log, "REG 1 Horizontal Displayed:%02x", vdc.regs[1]);
#endif
            break;

        case 2:                 /* R02  Horizontal Sync Position */
            if (vdc.regs[2] != oldval) {
                vdc.update_geometry = 1;
            }
#ifdef REG_DEBUG
            log_message(vdc.log, "REG 2 Horizontal Sync Pos:%02x", vdc.regs[2]);
#endif
            break;

        case 3:                 /* R03  Horizontal/Vertical Sync widths */
            if ((vdc.regs[3] & 0xF0u) != (oldval & 0xF0u)) {
                vdc.update_geometry = 1;
            }
#ifdef REG_DEBUG
            log_message(vdc.log, "REG 3 Hor/Ver Sync Width:%02x", vdc.regs[3]);
#endif
            break;

        case 4:                 /* R04  Vertical total (character) rows */
#ifdef REG_DEBUG
            log_message(vdc.log, "REG 4 Vertical Total :%02x", vdc.regs[4]);
#endif
            break;

        case 5:                 /* R05  Vertical total line adjust */
#ifdef REG_DEBUG
            log_message(vdc.log, "REG 5 Vertical Total Fine Adjust :%02x", vdc.regs[5]);
#endif
            break;

        case 6:                 /* R06  Number of display lines on screen */
            if (vdc.regs[6] != oldval) {
                vdc.update_geometry = 1;
            }
#ifdef REG_DEBUG
            log_message(vdc.log, "REG 6 Vertical Displayed :%02x", vdc.regs[6]);
#endif
            break;

        case 7:                 /* R07  Vertical sync position */
#ifdef REG_DEBUG
            log_message(vdc.log, "REG 7 Vertical Sync Position :%02x", vdc.regs[7]);
#endif
            break;

        case 8:                 /* R08  Interlace and Skew */
            if ((vdc.regs[8] & 0x03) == 3)  {   /* interlace sync and video */
                vdc.interlaced = 1;
                vdc.raster.canvas->videoconfig->interlaced = 1;
            } else if ((vdc.regs[8] & 0x03) == 1)  {   /* interlace sync */
                /* we don't set vdc.interlaced here because in interlace sync the fields are identical,
                   they are just offset, so the VDC behaviour doesn't change, only the renderer */
                vdc.interlaced = 0;
                vdc.raster.canvas->videoconfig->interlaced = 1;
            } else {    /* 0x00 or 0x02 are non-interlaced */
                vdc.interlaced = 0;
                vdc.raster.canvas->videoconfig->interlaced = 0;
            }
            /* vdc.update_geometry = 1; */
#ifdef REG_DEBUG
            log_message(vdc.log, "REG 8 Interlace:%02x", vdc.regs[8]);
#endif
            break;

        case 9:                 /* R09  Rasters between two display lines */
            if (slots_position(maincpu_clk) < ROW_END_AT) {
                vdc_row_end_changed();
            } else if (slots_position(maincpu_clk) >= ROW_COMPARE_FROM) {
                vdc_compare_row_end(oldval);
                vdc_compare_row_end(vdc.regs[9]);
            }
            if ((vdc.regs[9] & 0x1fu) != (oldval & 0x1fu)) {
                vdc.raster_ycounter_max = vdc.regs[9] & 0x1f;
                if (vdc.raster_ycounter_max < 16) {
                    vdc.bytes_per_char = 16;
                } else {
                    vdc.bytes_per_char = 32;
                }
            }
            /* set the attribute offset to 3 if reg[9] transitions from 0 on the last row to
               correctly (?) emulate the 8x1 colour cell VDC trick in RFOVDC FLI picture */
            if (((oldval & 0x1fu) == 0) && (vdc.row_counter == (vdc.regs[6]-1))) {
                vdc.attribute_offset = 3;
            }
#ifdef REG_DEBUG
            log_message(vdc.log, "Character Total Vertical %i", vdc.regs[9]);
#endif
            break;

        case 10:                /* R10  Cursor Mode, Start Scan */
            break;

        case 11:                /* R11  Cursor End Scan */
            break;

        case 12:                /* R12  Display Start Address hi */
        case 13:                /* R13  Display Start Address lo */
            /* Screen address will be taken after last displayed line.  */
#ifdef REG_DEBUG
            log_message(vdc.log, "Update screen_adr: %x.", vdc.screen_adr);
#endif
            break;

        case 14:
        case 15:                /* R14-5 Cursor location HI/LO */
            vdc.crsrpos = (vdc.regs[14] << 8) | vdc.regs[15];
            break;

        case 16:                /* R16/17 Light Pen hi/lo */
        case 17:
            /* lightpen registers are read-only, so put the old value back */
            vdc.regs[vdc.update_reg] = oldval;
            break;

        case 18:                /* R18/19 Update Address hi/lo */
        case 19:
            vdc.update_adr = ((vdc.regs[18] << 8) | vdc.regs[19]);
            /* writing to 19 makes the VDC read its memory, writing to 18 doesn't */
            if (vdc.update_reg == 19) {
                slots_request(CPU_AHEAD);
            }
            break;

        case 20:                /* R20/21 Attribute Start Address hi/lo */
        case 21:
            /* Attribute address will be taken after last displayed line.  */
#ifdef REG_DEBUG
            log_message(vdc.log, "Update attribute_adr: %x.", vdc.attribute_adr);
#endif
            break;

        case 22:                /* R22 Character Horizontal Size Control */
            /* TODO - changes to this register are real time, so need raster_changes() type call, but why bother... */
            vdc_calculate_charwidth();
            vdc_calculate_xsync();
            if (((vdc.regs[22] ^ oldval) & 0xf0) == 0 && vdc.regs[22] != oldval) {
                /* only how much of each character is displayed */
                picture_changed(22, oldval);
            }
#ifdef REG_DEBUG
            log_message(vdc.log, "REG 22 only partially supported!");
#endif
            break;

        case 23:                /* R23 Vert. Character Pxl Spc */
            vdc_compare_height();
#ifdef REG_DEBUG
            log_message(vdc.log, "Vert. Character Pxl Spc %i.",
                        vdc.regs[23] & 0x1f);
#endif
            break;

        case 24:
            if (vdc.regs[24] & 0x20) {
                vdc.attribute_blink = vdc.frame_counter & 16;
            } else {
                vdc.attribute_blink = vdc.frame_counter & 8;
            }
            if ((vdc.regs[24] ^ oldval) & VDC_REVERSE_ATTR) {
                picture_changed(24, oldval);
            }
#ifdef REG_DEBUG
            log_message(vdc.log, "Vertical Smooth Scroll %i.", vdc.regs[24] & 0x1f);
            log_message(vdc.log, "Blink frequency: %s.",
                        (vdc.regs[24] & 0x20) ? "1/32" : "1/16");
            log_message(vdc.log, "Screen mode: %s.",
                        (vdc.regs[24] & 0x40) ? "reverse" : "normal");
#endif
            break;

        case 25:
            if (slots.asked && (vdc.regs[25] & 0x40) && !(oldval & 0x40) && slots_position(maincpu_clk) < FETCH_ASKED_AT) {
                slots.fetch_wanted[1] = 1;
            }
            if ((vdc.regs[25] & 0x0Fu) != (oldval & 0x0Fu)) {
                /* Horizontal smooth scroll */
#ifdef ALLOW_UNALIGNED_ACCESS
                /* Smooth scroll behaviour differs between VDC versions:
                Incrementing HSS always moves the screen contents to the right,
                but in v0 VDC, the left border moves to the right as well(!),
                which makes scrolling almost totally useless.
                Also, v0 VDC has another, even more serious bug:
                if xsmooth == (vdc.regs[22] >> 4), pixel data of leftmost char
                is missing (inside border?) so pixel data and attributes are out
                of sync! This also affects the hardware cursor, which appears to
                be located one char to the right.
                In v1/v2 VDC, the bugs are fixed: the border is fixed so only
                the rightmost pixel of the leftmost char is visible, which is
                why (vdc.regs[22] >> 4) has to be used as xsmooth init value. */
                if (vdc.revision == VDC_REVISION_0) {
                    /* v0 VDC, incrementing HSS moves border and screen to the right */
                    vdc.v0xscroll = (vdc.regs[25] & 0x0F);
                    vdc.xsmooth = (vdc.regs[22] >> 4) & 0x0F;
                } else {
                    /* v1/2 VDC, incrementing HSS moves screen to the right */
                    vdc.v0xscroll = 0;
                    vdc.xsmooth = (vdc.regs[25] & 0x0F);
                }
                vdc.border_width = vdc.iborder_width + vdc.v0xscroll;
                vdc.raster.xsmooth = 0;
                /* Hack to get the line redrawn because we are not actually using the xsmooth in raster
                (so the xsmooth color is irrelevant, but changing it still forces a repaint of the line) */
                vdc.raster.xsmooth_color++;
#else
                vdc.xsmooth = (vdc.regs[22] >> 4) - ((vdc.regs[25] & 0x10) ? 1 : 0);
                vdc.raster.xsmooth = 0;
#endif
            }
            if ((vdc.regs[25] & 0x10u) != (oldval & 0x10u)) {
                /* Double-Pixel Mode */
                vdc.update_geometry = 1;
            }
            vdc_calculate_charwidth();
            vdc_calculate_xsync();
            if (((vdc.regs[25] ^ oldval) & 0xef) && !((vdc.regs[25] ^ oldval) & 0x10)) {
                picture_changed(25, oldval);
            }
#ifdef REG_DEBUG
            log_message(vdc.log, "Video mode: %s.",
                        (vdc.regs[25] & 0x80) ? "bitmap" : "text");
            log_message(vdc.log, "Color source: %s.",
                        (vdc.regs[25] & 0x40) ? "attribute space" : "register 26");
            if (vdc.regs[25] & 0x20) {
                log_message(vdc.log, "Semi-Graphics Mode");
            }
            if (vdc.regs[25] & 0x10) {
                log_message(vdc.log, "Double-Pixel Mode unsupported!");
            }
#endif
            break;

        case 26:
            /* TODO - figure out if this was really needed. Doesn't seem to make a difference.
                Original Comment: repaint if something changes and we are not in graphics attribute mode */
            /* if ((vdc.regs[26] != oldval) && ((vdc.regs[25] & 0xC0) != 0xC0)) {
                vdc.force_repaint = 1;
            }   */
            if ((vdc.regs[26] & 0x0Fu) != (oldval & 0x0Fu)) {
                /* Background colour changes */
                /* TODO - calculate a real current horizontal raster position for this call (2nd value) */
                /* based on blacky_stardust calculations, calculating current_x_pixel should be like:
                current_x_pixel = pixels_per_line / (vdc.xsync_increment >> 16) * (current_cycle - vdc_line_start) */
                /* int current_x_pixel = 0; */
                /*        if (((vdc.xsync_increment * (maincpu_clk - vdc.vdc_line_start)) >> 16) != 0) {
                            current_x_pixel = (long long) (vdc.regs[0] + 1) * ((vdc.regs[22] >> 4) + 1) / ((vdc.xsync_increment * (maincpu_clk - vdc.vdc_line_start)) >> 16);
                        }
            */
                /* TODO get rid of this when it works properly */
                /*     fprintf(stderr, "current_x_pixel=%1i\n", current_x_pixel);
                     raster_changes_border_add_int(&vdc.raster,
                     current_x_pixel,
                     (int*)&vdc.raster.border_color,
                     (vdc.regs[26] & 0x0F));
                     vdc.raster.xsmooth_color = vdc.regs[26] & 0x0F; */
                /* Set the xsmooth area too for the 0-7pixel gap between border & foreground */

                vdc.raster.border_color = (vdc.regs[26] & 0x0F);
            }
            if (vdc.regs[26] != oldval) {
                picture_changed(26, oldval);
            }
#ifdef REG_DEBUG
            log_message(vdc.log, "Color register %x.", vdc.regs[26]);
#endif
            break;

        case 27:                /* R27  Row/Adrs. Increment */
            /* We need to redraw the current line if this changes,
            as cache will be wrong. Uses xsmooth_color hack (see reg 25) */
            vdc.raster.xsmooth_color++;
            slots_run((slots_position(maincpu_clk) + 0xffff) >> 16);
            slots_skip(slots_position(maincpu_clk) >> 16);
            vdc_bitmap_skip_changes((slots_position(maincpu_clk) >> 16) - slots.refresh_from);
            vdc.skip_after_line = vdc.regs[27];
            /* emulate quirk of v0, where 0 means 0 and all other values mean one more! */
            if ((vdc.revision == VDC_REVISION_0) && (vdc.regs[27])) {
                vdc.skip_after_line++;
            }
#ifdef REG_DEBUG
            log_message(vdc.log, "Row/Adrs. Increment %i.", vdc.regs[27]);
#endif
            break;

        case 28:                /* Character pattern address and memory type */
            /* FIXME reg28 bit 4 sets RAM addressing. it does *not* show how much ram is installed */
            vdc.chargen_adr = ((vdc.regs[28] << 8) & 0xe000);
            if ((vdc.regs[28] ^ oldval) & 0xe0) {
                picture_changed(28, oldval);
            }
#ifdef REG_DEBUG
            log_message(vdc.log, "Update chargen_adr: %x.", vdc.chargen_adr);
#endif
            break;

        case 30:                /* Word Count + initiate fill or copy */
            slots_request(CPU_BLOCK);
            break;

        case 31:                /* Data for memory write */
            if (slots.cpu == CPU_BLOCK && slots.copy_read_slot == slots.slot - 1) {
                /* a copy puts a byte into this register at the same time: the result is both, ANDed */
                vdc.regs[31] &= oldval;
            }
            slots_request(CPU_WRITE);
            slots.read_ahead = value;
            copy_forget();
            slots.read_slot = -1;
            break;

        case 32:                /* R32/33 Block Start Address hi/lo */
        case 33:
            break;

        case 34:                /* R34  Display Enable Begin */
#ifdef REG_DEBUG
            log_message(vdc.log, "REG 34 unsupported!");
#endif
            break;

        case 35:                /* R35  Display Enable End */
#ifdef REG_DEBUG
            log_message(vdc.log, "REG 35 unsupported!");
#endif
            break;

        case 36:                /* R36  DRAM Refresh Rate */
#ifdef REG_DEBUG
            log_message(vdc.log, "REG 36 unsupported!");
#endif
            break;

        case 37:                /* R37  Vertical/Horizontal Sync Polarity on 8568 (128DCR) only */
#ifdef REG_DEBUG
            log_message(vdc.log, "REG 37 unsupported!");
#endif
            break;
    }
}


uint8_t vdc_read(uint16_t addr)
{
    uint8_t retval;

    machine_handle_pending_alarms(0);

    if (addr & 1) { /* read $d601 (and mirrors $d603/5/7....$d6ff)  */
        /*log_message(vdc.log, "read: addr = %x", addr);*/
        slots_update();

        if (vdc.update_reg == 31) {
            read_ahead_update(slots_position(maincpu_clk));
            retval = slots.read_ahead;
            slots_request(CPU_READ);
            return retval;
        }

        /* reset light pen flag if either light pen position register is read */
        if (vdc.update_reg == 16 || vdc.update_reg == 17) {
            vdc.light_pen.triggered = 0;
        }

        if (vdc.update_reg < 38) {
            retval = vdc.regs[vdc.update_reg] | regmask[vdc.update_reg];
            if (vdc.revision != VDC_REVISION_2) {
                /* the 8563 has no R37, and R28 bit 5 is always 1 */
                if (vdc.update_reg == 37) {
                    retval = 0xff;
                } else if (vdc.update_reg == 28) {
                    retval |= 0x20;
                }
            }
            return retval;
        }

        return 0xff; /* return 0xFF for invalid register numbers */
    } else { /* read $d600 (and mirrors $d602/4/6....$d6fe) */
        retval = vdc.revision;

        /* Status ($80) is set when the VDC is ready for the next register access. */
        if (slots_ready()) {
            retval |= 0x80;
        }

        /* Emulate lightpen flag. */
        if (vdc.light_pen.triggered) {
            retval |= 0x40;
        }

        /* Emulate VBLANK bit. If the bit is set, we are in the top or bottom border. If zero we are in the active area.
           Confusingly this has nothing to do with vertical retrace or vertical sync pulse, despite the name & what documentation says. */
        if (!vdc.display_enable) {
            retval |= 0x20;
        }

        return retval;
    }
}


uint8_t vdc_peek(uint16_t addr)    /* No sidefx read of external VDC registers */
{
    if (addr & 1) { /* read $d601 (and mirrors $d603/5/7....$d6ff)  */

        /* Read VDCs RAM without incrementing the pointer */
        if (vdc.update_reg == 31) {
            return (slots.read_slot >= 0) ? slots.read_next : slots.read_ahead;
        }

        /* Make sure light pen flag is not altered if either light pen position register is read */
        if (vdc.update_reg == 16 || vdc.update_reg == 17) {
            return (vdc.regs[vdc.update_reg]);
        }

        return vdc_read(addr);  /* Use existing read function for rest */
    } else {    /* read $d600 (and mirrors $d602/4/6....$d6fe) */
        /* read of $d600 is non destructive, so just use the value calculated in vdc_read() */
        return vdc_read(addr);
    }
}

/* address translation function for a 16KB VDC in 64KB mode, used by read/write functions below */
static uint16_t vdc_16k_to_64k_map(uint16_t address)
{
    uint16_t new_address = address & 0x80ff;
    uint16_t tmp = address & 0x3f00;
    uint16_t low_bit = address & 0x0100;

    tmp <<= 1;
    tmp |= low_bit;
    new_address |= tmp;
    return new_address;
}

/* address translation function for a 64KB VDC in 16KB mode, used by read/write functions below */
static uint16_t vdc_64k_to_16k_map(uint16_t address)
{
    uint16_t new_address = address & 0x00ff;
    uint16_t tmp = address & 0x7e00;

    tmp >>= 1;
    new_address |= tmp;
    return new_address;
}

uint8_t vdc_ram_read(uint16_t addr)
{   /* perform necessary address translations when memory configuration doesn't match memory addressing */
    if (vdc.regs[28] & 0x10) {
        if (vdc_resources.vdc_64kb_expansion) {
            /* 64KB addressing, 4464 chips 64KB */
            return vdc.ram[addr];
        } else {
            /* 64KB addressing, 4416 chips 16KB */
            return vdc.ram[vdc_64k_to_16k_map(addr)];
        }
    } else {
        if (vdc_resources.vdc_64kb_expansion) {
            /* 16KB addressing, 4464 chips 64KB */
            return vdc.ram[vdc_16k_to_64k_map(addr)];
        } else {
            /* 16KB addressing, 4416 chips 16KB */
            return vdc.ram[addr & 0x3fff];
        }
    }
}

void vdc_ram_store(uint16_t addr, uint8_t value)
{   /* as above but for storing to VDC ram with appropriate address translation*/
    if (vdc.regs[28] & 0x10) {
        if (vdc_resources.vdc_64kb_expansion) {
            /* 64KB addressing, 4464 chips 64KB */
            vdc.ram[addr] = value;
        } else {
            /* 64KB addressing, 4416 chips 16KB */
            vdc.ram[vdc_64k_to_16k_map(addr)] = value;
        }
    } else {
        if (vdc_resources.vdc_64kb_expansion) {
            /* 16KB addressing, 4464 chips 64KB */
            vdc.ram[vdc_16k_to_64k_map(addr)] = value;
        } else {
            /* 16KB addressing, 4416 chips 16KB */
            vdc.ram[addr & 0x3fff] = value;
        }
    }
}


int vdc_dump(void)
{
    unsigned int r, c, regnum=0, location, size;

    /* Dump the internal VDC registers */
    mon_out("VDC Internal Registers:\n");
    for (r = 0; r < 3; r++) {
        mon_out("%02x: ", regnum);
        for (c = 0; c < 16; c++) {
            if (regnum <= 37) {
                mon_out("%02x ", (unsigned int)(vdc.regs[regnum] | regmask[regnum]));
            }
            regnum++;
            if ((c & 3) == 3) {
                mon_out(" ");
            }
        }
        mon_out("\n");
    }
    mon_out("\nVDC Revision   : %u", vdc.revision);
    mon_out("\nVertical Blanking Period: ");
    mon_out(((vdc.raster.current_line <= vdc.border_height) || (vdc.raster.current_line > (vdc.border_height + vdc.screen_ypix))) ? "Yes" : "No");
    mon_out("\nLight Pen Triggered: ");
    mon_out(vdc.light_pen.triggered ? "Yes" : "No");
    mon_out("\nStatus         : ");
    mon_out(slots_ready() ? "Ready" : "Busy");
    mon_out("\nActive Register: %d", vdc.update_reg);
    mon_out("\nAddress Mask   : $%04x",
            (unsigned int)vdc.vdc_address_mask);
    mon_out("\nMemory Address : $%04x",
            (unsigned int)((vdc.regs[18] << 8) + vdc.regs[19]));
    mon_out("\nBlockCopySource: $%04x",
            (unsigned int)((vdc.regs[32] << 8) + vdc.regs[33]));
    mon_out("\nDisplay Mode   : ");
    mon_out(vdc.regs[25] & 0x80 ? "Bitmap" : "Text");
    mon_out(vdc.regs[25] & 0x40 ? " & Attributes" : ", no Attributes");
    mon_out(vdc.regs[25] & 0x20 ? ", Semigraphic" : "");
    mon_out(vdc.regs[24] & 0x40 ? ", Reverse" : "");
    if ((vdc.regs[8] & 0x03) == 3)  {   /* interlace sync and video */
        mon_out(", Interlaced Sync & Video");
    } else if ((vdc.regs[8] & 0x03) == 1)  {   /* interlace sync */
        mon_out(", Interlaced Sync");
    } else {    /* 0x00 or 0x02 are non-interlaced */
        mon_out(", Non-Interlaced");
    }
    if (vdc.regs[25] & 0x10) { /* double pixel mode aka 40column mode */
        mon_out(", Pixel Double");
        mon_out("\nScreen Size    : %d x %d chars", vdc.regs[1], vdc.regs[6]);
        mon_out("\nCharacter Size : %d x %d pixels (%d x %d visible)", vdc.regs[22] >> 4, (vdc.regs[9] & 0x1f) + 1, (vdc.regs[22] & 0x0f) + 1, (vdc.regs[23] & 0x1f) + 1);
        mon_out("\nActive Pixels  : %d x %d", vdc.regs[1] * (vdc.regs[22] >> 4), vdc.regs[6] * ((vdc.regs[9] & 0x1f) + 1));
        mon_out("\nFrame inc. Sync: %d x %d @ %f fps", (vdc.regs[0] + 1) * (vdc.regs[22] >> 4), (vdc.regs[4] + 1) * ((vdc.regs[9] & 0x1f) + 1) + (vdc.regs[5] & 0x1f),
                                    VDC_DOT_CLOCK / (2 * (vdc.regs[0] + 1) * (vdc.regs[22] >> 4) * ((vdc.regs[4] + 1) * ((vdc.regs[9] & 0x1f) + 1) + (vdc.regs[5] & 0x1f))));
    } else {
        mon_out("\nScreen Size    : %d x %d chars", vdc.regs[1], vdc.regs[6]);
        mon_out("\nCharacter Size : %d x %d pixels (%d x %d visible)", (vdc.regs[22] >> 4) + 1, (vdc.regs[9] & 0x1f) + 1, (vdc.regs[22] & 0x0f) + 1, (vdc.regs[23] & 0x1f) + 1);
        mon_out("\nActive Pixels  : %d x %d", vdc.regs[1] * ((vdc.regs[22] >> 4) + 1), vdc.regs[6] * ((vdc.regs[9] & 0x1f) + 1));
        mon_out("\nFrame inc. Sync: %d x %d @ %f fps", (vdc.regs[0] + 1) * ((vdc.regs[22] >> 4) + 1), (vdc.regs[4] + 1) * ((vdc.regs[9] & 0x1f) + 1) + (vdc.regs[5] & 0x1f),
                                    VDC_DOT_CLOCK / ((vdc.regs[0] + 1) * ((vdc.regs[22] >> 4) + 1) * ((vdc.regs[4] + 1) * ((vdc.regs[9] & 0x1f) + 1) + (vdc.regs[5] & 0x1f))));
    }

    location = ((vdc.regs[12] << 8) + vdc.regs[13]);
    if (vdc.regs[25] & 0x80 ) {
        size = vdc.regs[1] * vdc.regs[6] * ((vdc.regs[9] & 0x1f) + 1);  /* bitmap size */
    } else {
        size = vdc.regs[1] * vdc.regs[6];   /* text mode size */
    }
    mon_out("\nScreen Memory  : $%04x-$%04x (Size $%04x)", location, (location + size - 1), size);

    location = ((vdc.regs[20] << 8) + vdc.regs[21]);
    size = vdc.regs[1] * vdc.regs[6];
    mon_out("\nAttrib Memory  : $%04x-$%04x (Size $%04x)", location, (location + size - 1), size);

    location = ((vdc.regs[28] & 0xE0) << 8);
    size = 0x200 * vdc.bytes_per_char; /* 0x2000 or 0x4000, depending on character height */
    mon_out("\nCharset Memory : $%04x-$%04x (Size $%04x)", location, (location + size - 1), size);

    mon_out("\nCursor Address : $%04x",
            (unsigned int)(((vdc.regs[14] << 8) + vdc.regs[15])));
    mon_out("\n");
    return 0;
}
