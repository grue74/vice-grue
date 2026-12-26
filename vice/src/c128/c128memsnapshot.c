/*
 * c128memsnapshot.c -- C128 memory snapshot handling.
 *
 * Written by
 *  Andreas Boose <viceteam@t-online.de>
 *  Ettore Perazzoli <ettore@comm2000.it>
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

#include <stdio.h>
#include <string.h>

#include "c64cart.h"
#include "c128.h"
#include "c128-resources.h"
#include "c128mem.h"
#include "c128memrom.h"
#include "c128memsnapshot.h"
#include "c128mmu.h"
#include "c128rom.h"
#include "cartridge.h"
#include "log.h"
#include "mem.h"
#include "resources.h"
#include "snapshot.h"
#include "tpi.h"
#include "types.h"
#include "uiapi.h"
#include "c64cia.h"
#include "c64pla.h"
#include "viciitypes.h"
#include "z80.h"
#include "c128.h"
#ifdef X128SC
#include "c128cpusc.h"
#endif

#if defined(HAVE_RS232DEV) || defined(HAVE_RS232NET)
#include "c64acia.h"
#endif

static log_t c128_snapshot_log = LOG_DEFAULT;


/* C128ROM 0.0 snapshot module format:

   type  | name    | description
   -----------------------------
   ARRAY | KERNAL  | 8192 BYTES of KERNAL ROM data
   ARRAY | BASIC LO| 16384 BYTES of BASIC ROM data
   ARRAY | BASIC HI| 16384 BYTES of BASIC ROM data
   ARRAY | CHARGEN | 8192 BYTES of CHARGEN ROM data
 */

static char snap_rom_module_name[] = "C128ROM";
#define SNAP_ROM_MAJOR 0
#define SNAP_ROM_MINOR 0

static int mem_write_rom_snapshot_module(snapshot_t *s)
{
    snapshot_module_t *m;

    /* Main memory module.  */

    m = snapshot_module_create(s, snap_rom_module_name, SNAP_ROM_MAJOR, SNAP_ROM_MINOR);
    if (m == NULL) {
        return -1;
    }

    if (SMW_BA(m, c128memrom_kernal_rom, C128_KERNAL_ROM_SIZE) < 0
            || SMW_BA(m, c128memrom_basic_rom, C128_BASIC_ROM_SIZE) < 0
            || SMW_BA(m, c128memrom_basic_rom + C128_BASIC_ROM_SIZE,
                C128_EDITOR_ROM_SIZE) < 0
            || SMW_BA(m, mem_chargen_rom, C128_CHARGEN_ROM_SIZE) < 0) {
        goto fail;
    }

    /* FIXME: save cartridge ROM (& RAM?) areas:
       first write out the configuration, i.e.
       - type of cartridge (banking scheme type)
       - state of cartridge (active/which bank, ...)
       then the ROM/RAM arrays:
       - cartridge ROM areas
       - cartridge RAM areas
    */

    return snapshot_module_close(m);

fail:
    if (m != NULL) {
        snapshot_module_close(m);
    }
    return -1;
}

#define NUM_TRAP_DEVICES 9  /* FIXME: is there a better constant ? */
static int trapfl[NUM_TRAP_DEVICES];
static int trapdevices[NUM_TRAP_DEVICES + 1] = { 1, 4, 5, 6, 7, 8, 9, 10, 11, -1 };

static void get_trapflags(void)
{
    int i;
    for(i = 0; trapdevices[i] != -1; i++) {
        resources_get_int_sprintf("TrapDevice%d", &trapfl[i], trapdevices[i]);
    }
}

static void clear_trapflags(void)
{
    int i;
    for(i = 0; trapdevices[i] != -1; i++) {
        resources_set_int_sprintf("TrapDevice%d", 0, trapdevices[i]);
    }
}

static void restore_trapflags(void)
{
    int i;
    for(i = 0; trapdevices[i] != -1; i++) {
        resources_set_int_sprintf("TrapDevice%d", trapfl[i], trapdevices[i]);
    }
}

static int mem_read_rom_snapshot_module(snapshot_t *s)
{
    uint8_t major_version, minor_version;
    snapshot_module_t *m;

    /* Main memory module.  */

    m = snapshot_module_open(s, snap_rom_module_name, &major_version, &minor_version);

    /* This module is optional.  */
    if (m == NULL) {
        return 0;
    }

    /* disable traps before loading the ROM */
    get_trapflags();
    clear_trapflags();

    /* Do not accept higher versions than current */
    if (snapshot_version_is_bigger(major_version, minor_version, SNAP_ROM_MAJOR, SNAP_ROM_MINOR)) {
        snapshot_set_error(SNAPSHOT_MODULE_HIGHER_VERSION);
        log_error(c128_snapshot_log,
                  "MEM: Snapshot module version (%d.%d) newer than %d.%d.",
                  major_version, minor_version,
                  SNAP_ROM_MAJOR, SNAP_ROM_MINOR);
        goto fail;
    }

    if (SMR_BA(m, c128memrom_kernal_rom, C128_KERNAL_ROM_SIZE) < 0
            || SMR_BA(m, c128memrom_basic_rom, C128_BASIC_ROM_SIZE) < 0
            || SMR_BA(m, c128memrom_basic_rom + C128_BASIC_ROM_SIZE,
                C128_EDITOR_ROM_SIZE) < 0
            || SMR_BA(m, mem_chargen_rom, C128_CHARGEN_ROM_SIZE) < 0) {
        goto fail;
    }

    log_warning(c128_snapshot_log, "Dumped Romset files and saved settings will represent\nthe state before loading the snapshot!");

    memcpy(c128memrom_kernal_trap_rom, c128memrom_kernal_rom, C128_KERNAL_ROM_SIZE);

    c128rom_basic_checksum();
    c128rom_kernal_checksum();

    /* enable traps again when necessary */
    restore_trapflags();

    return 0;

fail:

    /* enable traps again when necessary */
    restore_trapflags();

    if (m != NULL) {
        snapshot_module_close(m);
    }
    return -1;
}

/* C128MEM 0.0 snapshot module format:

   type       | name                | version | description
   ---------------------------------------------------
   11 * BYTE  | mmu regs            |   0.0   | dump of mmu registers
   ARRAY      | RAM                 |   0.0   | 0x40000 BYTES of RAM data

 */

static char snap_module_name[] = "C128MEM";
#define SNAP_MAJOR 0
#define SNAP_MINOR 0

int c128_snapshot_write_module(snapshot_t *s, int save_roms)
{
    snapshot_module_t *m;
    uint16_t i;

    /* Main memory module.  */

    m = snapshot_module_create(s, snap_module_name, SNAP_MAJOR, SNAP_MINOR);
    if (m == NULL) {
        return -1;
    }

    /* Assuming no side-effects.  */
    for (i = 0; i < 11; i++) {
        if (SMW_B(m, mmu_read(i)) < 0) {
            goto fail;
        }
    }

    if (SMW_BA(m, mem_ram, C128_RAM_SIZE) < 0) {
        goto fail;
    }

    if (snapshot_module_close(m) < 0) {
        goto fail;
    }
    m = NULL;

    if (save_roms && mem_write_rom_snapshot_module(s) < 0) {
        goto fail;
    }

    if (cartridge_snapshot_write_modules(s) < 0) {
        goto fail;
    }

    return 0;

fail:
    if (m != NULL) {
        snapshot_module_close(m);
    }
    return -1;
}

int c128_snapshot_read_module(snapshot_t *s)
{
    uint8_t major_version, minor_version;
    snapshot_module_t *m;
    uint16_t i;
    uint8_t byte;

    /* Main memory module.  */

    m = snapshot_module_open(s, snap_module_name, &major_version, &minor_version);

    if (m == NULL) {
        return -1;
    }

    /* Do not accept higher versions than current */
    if (snapshot_version_is_bigger(major_version, minor_version, SNAP_MAJOR, SNAP_MINOR)) {
        snapshot_set_error(SNAPSHOT_MODULE_HIGHER_VERSION);
        log_error(c128_snapshot_log,
                  "MEM: Snapshot module version (%d.%d) newer than %d.%d.",
                  major_version, minor_version,
                  SNAP_MAJOR, SNAP_MINOR);
        goto fail;
    }

    for (i = 0; i < 11; i++) {
        if (SMR_B(m, &byte) < 0) {
            goto fail;
        }
        mmu_store(i, byte);     /* Assuming no side-effects */
    }

    if (SMR_BA(m, mem_ram, C128_RAM_SIZE) < 0) {
        goto fail;
    }

    /* pla_config_changed(); */

    if (snapshot_module_close(m) < 0) {
        goto fail;
    }
    m = NULL;

    if (mem_read_rom_snapshot_module(s) < 0) {
        goto fail;
    }

    if (cartridge_snapshot_read_modules(s) < 0) {
        goto fail;
    }

    return 0;

fail:
    if (m != NULL) {
        snapshot_module_close(m);
    }
    return -1;
}

/* ------------------------------------------------------------------------- */

/* C128EXTRA 0.0 snapshot module format, for what C128MEM lacks (it saves what the
   CPU reads from the MMU). Older snapshots don't have it.

   type       | name                | description
   -------------------------------------------
   13 * BYTE  | mmu                 | registers 0-10 as written, P0H and P1H latch
   5 * BYTE   | CPU port            | data, dir, data out, data read, dir read
   CLOCK      | pport bit6 clock    |
   CLOCK      | pport bit7 clock    |
   4 * BYTE   | bits 6 and 7        | states, falloff flags
   ...        | Z80                 | see z80_snapshot_write()
   ...        | 8502, VIC-IIe       | x128sc: see c128cpusc_snapshot_write()
 */

static const char snap_extra_module_name[] = "C128EXTRA";
#define SNAP_EXTRA_MAJOR 0
#define SNAP_EXTRA_MINOR 0

int c128_snapshot_write_extra_module(snapshot_t *s)
{
    snapshot_module_t *m;
    uint8_t mmu_data[MMU_SNAPSHOT_SIZE];

    m = snapshot_module_create(s, snap_extra_module_name, SNAP_EXTRA_MAJOR, SNAP_EXTRA_MINOR);
    if (m == NULL) {
        return -1;
    }

    mmu_to_snapshot(mmu_data);

    if (0
        || SMW_BA(m, mmu_data, MMU_SNAPSHOT_SIZE) < 0
        || SMW_B(m, pport.data) < 0
        || SMW_B(m, pport.dir) < 0
        || SMW_B(m, pport.data_out) < 0
        || SMW_B(m, pport.data_read) < 0
        || SMW_B(m, pport.dir_read) < 0
        || SMW_CLOCK(m, pport.data_set_clk_bit6) < 0
        || SMW_CLOCK(m, pport.data_set_clk_bit7) < 0
        || SMW_B(m, pport.data_set_bit6) < 0
        || SMW_B(m, pport.data_set_bit7) < 0
        || SMW_B(m, pport.data_falloff_bit6) < 0
        || SMW_B(m, pport.data_falloff_bit7) < 0
        || z80_snapshot_write(m) < 0
#ifdef X128SC
        || c128cpusc_snapshot_write(m) < 0
#endif
        ) {
        snapshot_module_close(m);
        return -1;
    }

    return snapshot_module_close(m);
}

int c128_snapshot_read_extra_module(snapshot_t *s)
{
    snapshot_module_t *m;
    uint8_t major_version, minor_version;
    uint8_t mmu_data[MMU_SNAPSHOT_SIZE];

    m = snapshot_module_open(s, snap_extra_module_name, &major_version, &minor_version);
    if (m == NULL) {
#ifdef X128SC
        return -1;
#else
        /* an older snapshot */
        return 0;
#endif
    }

    if (snapshot_version_is_bigger(major_version, minor_version, SNAP_EXTRA_MAJOR, SNAP_EXTRA_MINOR)) {
        snapshot_set_error(SNAPSHOT_MODULE_HIGHER_VERSION);
        goto fail;
    }

    if (0
        || SMR_BA(m, mmu_data, MMU_SNAPSHOT_SIZE) < 0
        || SMR_B(m, &pport.data) < 0
        || SMR_B(m, &pport.dir) < 0
        || SMR_B(m, &pport.data_out) < 0
        || SMR_B(m, &pport.data_read) < 0
        || SMR_B(m, &pport.dir_read) < 0
        || SMR_CLOCK(m, &pport.data_set_clk_bit6) < 0
        || SMR_CLOCK(m, &pport.data_set_clk_bit7) < 0
        || SMR_B(m, &pport.data_set_bit6) < 0
        || SMR_B(m, &pport.data_set_bit7) < 0
        || SMR_B(m, &pport.data_falloff_bit6) < 0
        || SMR_B(m, &pport.data_falloff_bit7) < 0) {
        goto fail;
    }

    mmu_from_snapshot(mmu_data);
    mem_pla_config_changed();
    cia1_set_extended_keyboard_rows_mask(vicii.regs[0x2f]);

    if (0
        || z80_snapshot_read(m) < 0
#ifdef X128SC
        || c128cpusc_snapshot_read(m) < 0
#endif
        ) {
        goto fail;
    }

    return snapshot_module_close(m);

fail:
    snapshot_module_close(m);
    return -1;
}
