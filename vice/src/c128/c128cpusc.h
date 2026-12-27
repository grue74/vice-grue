/*
 * c128cpusc.h - Emulation of the 8502 processor, cycle by cycle (x128sc).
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

#ifndef VICE_C128CPUSC_H
#define VICE_C128CPUSC_H

#include "types.h"

/* One system cycle while the Z80 has the bus */
int c128cpusc_z80_cycle(int *ba_late);

/* The IRQ comes from a new CIA: half a cycle later than irq_clk tells */
int c128cpusc_irq_is_late(void);

/* What a snapshot needs besides the common modules (c128memsnapshot.c) */
struct snapshot_module_s;
int c128cpusc_snapshot_write(struct snapshot_module_s *m);
int c128cpusc_snapshot_read(struct snapshot_module_s *m);

/* Connect the REU to the VIC-II's cycles */
void c128cpusc_init(void);

/* Is I/O visible at $D000-$DFFF now? (c128mem.c) */
int c128_mem_io_visible(void);
uint8_t c128_mem_held_byte(uint16_t addr);

/* DMA read in a cycle with BA low (c128mem.c) */
uint8_t c128_mem_dma_read_ba_low(uint16_t addr);

#endif
