/*
 * vicii-cycle.h - Cycle based VIC-II emulation.
 *
 * Written by
 *  Hannu Nuotio <hannu.nuotio@tut.fi>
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

#ifndef VICE_VICII_CYCLE_H
#define VICE_VICII_CYCLE_H

int vicii_cycle(void);
int vicii_cycle_reu(void);
int vicii_ba_low_hides_io(void);
int vicii_ba_low_first(void);
int vicii_ba_low_late(void);
int vicii_ba_low_after_late(void);

/* BA in a cycle, as vicii_cycle_reu() returns it */
#define VICII_REU_BA_HIGH 0
#define VICII_REU_BA_LOW  1
#define VICII_REU_BA_LATE 2 /* goes low only after the cycle has started */
void vicii_steal_cycles(void);

void vicii_init_vsp_bug(void);

#endif
