/*
 * serial-iec-device.c
 *
 * Written by
 *  Andreas Boose <viceteam@t-online.de>
 *  David Hansel <david@hansels.net>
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

/* debug level, 0...8 */
#define IEC_DEVICE_DEBUG 0

#include "vice.h"

#include <stdio.h>
#include <string.h>

#include "alarm.h"
#include "cmdline.h"
#include "iec-ieee488-shared.h"
#include "iecbus.h"
#include "iecdrive.h"
#include "resources.h"
#include "serial-iec-device.h"
#include "serial.h"
#include "log.h"
#include "machine.h"
#include "maincpu.h"
#include "serial-iec-bus.h"

#if IEC_DEVICE_DEBUG > 0
#include <ctype.h>
#endif

void serial_iec_device_enable(unsigned int devnr);
void serial_iec_device_disable(unsigned int devnr);
static void serial_iec_device_exec_main(unsigned int devnr, CLOCK clk_value);
static void fast_reset(unsigned int devnr);

/* ------------------------------------------------------------------------- */


/* Called from indirect_callback() in iec-ieee488-shared.c */
static int set_iec_device_enable(int enable, void *param)
{
    unsigned int unit;

    unit = vice_ptr_to_uint(param);

    if ((unit < 4 || unit >= IECBUS_NUM)) {
        return -1;
    }

    if (enable) {
        serial_iec_device_enable(unit);
    } else {
        serial_iec_device_disable(unit);
    }

    iecbus_status_set(IECBUS_STATUS_IECDEVICE, unit, enable);

    return 0;
}

int serial_iec_device_resources_init(void)
{
    if (machine_class == VICE_MACHINE_VIC20) {
        /* FIXME: xvic does not use the generic iec code in src/iecbus/iecbus.c,
                  which makes iecdevice not work */
        return 0;
    }
    return iec_ieee_device_resources_init(set_iec_device_enable);
}

int serial_iec_device_cmdline_options_init(void)
{
    if (machine_class == VICE_MACHINE_VIC20) {
        /* FIXME: xvic does not use the generic iec code in src/iecbus/iecbus.c,
                  which makes iecdevice not work */
        return 0;
    }
    return iec_ieee_device_cmdline_options_init();
}

/*------------------------------------------------------------------------*/

/* Implement IEC devices here.  */

/*------------------------------------------------------------------------*/

/* Logging goes here.  */
#if IEC_DEVICE_DEBUG > 0
static log_t serial_iec_device_log = LOG_DEFAULT;
#endif

struct serial_iec_device_state_s {
    uint8_t enabled;
    uint8_t byte, state, flags, primary, secondary, secondary_prev;
    uint8_t st[16];
    CLOCK timeout;
    /* JiffyDOS */
    uint8_t jiffy;          /* JIFFY_... */
    uint8_t jiffy_step;     /* next step of the byte */
    uint8_t jiffy_count;    /* LOAD: bytes left in the block */
    CLOCK jiffy_sync;       /* the edge the byte's times are counted from */
    /* fast serial and burst */
    uint8_t fast;           /* FAST_... */
    uint8_t burst;          /* B_... */
    uint8_t burst_clk;      /* CLK at the last byte */
    uint8_t burst_file;     /* the file is open */
    uint8_t burst_last;     /* nothing left to read from it */
    uint8_t cmd_state;      /* CMD_... */
    unsigned int cmd_len;
    unsigned int out_len, out_pos;
    uint8_t cmd[256];       /* U0 command */
    uint8_t out[256];       /* status, count and data of a block */
    struct alarm_s *alarm;  /* sends the next burst byte */
};
typedef struct serial_iec_device_state_s serial_iec_device_state_t;

static int serial_iec_device_inited = 0;
static serial_iec_device_state_t serial_iec_device_state[IECBUS_NUM];


void serial_iec_device_init(void)
{
    unsigned int i;
#if IEC_DEVICE_DEBUG > 0
    serial_iec_device_log = log_open("Serial-IEC-Device");
    log_message(serial_iec_device_log, "serial_iec_device_init()");
#endif

    for (i = 0; i < IECBUS_NUM; i++) {
        serial_iec_device_state[i].enabled = 0;
        iecbus_device_write(i, (uint8_t)(IECBUS_DEVICE_WRITE_CLK | IECBUS_DEVICE_WRITE_DATA));
    }

    serial_iec_device_inited = 1;

    for (i = 0; i < IECBUS_NUM; i++) {
        if (iec_ieee_device_enabled[i]) {
            serial_iec_device_enable(i);
        }
    }
}


void serial_iec_device_reset(void)
{
    unsigned int i;

#if IEC_DEVICE_DEBUG > 0
    log_message(serial_iec_device_log, "serial_iec_device_reset()");
#endif

    for (i = 0; i < IECBUS_NUM; i++) {
        if (serial_iec_device_state[i].enabled) {
            iecbus_device_write(i, (uint8_t)(IECBUS_DEVICE_WRITE_CLK | IECBUS_DEVICE_WRITE_DATA));
            serial_iec_device_state[i].flags = 0;
            serial_iec_device_state[i].jiffy = 0;
            fast_reset(i);
            serial_iec_device_state[i].timeout = 0;
            memset(&serial_iec_device_state[i].st, 0, 15);
        }
    }
}


void serial_iec_device_enable(unsigned int devnr)
{
    if (!serial_iec_device_inited) {
        return;
    }

    if (!serial_iec_device_state[devnr].enabled) {
#if IEC_DEVICE_DEBUG > 0
        log_message(serial_iec_device_log,
                    "serial_iec_device_enable(%i)", devnr);
#endif
        serial_iec_device_state[devnr].enabled = 1;
        serial_iec_device_state[devnr].flags = 0;
        serial_iec_device_state[devnr].jiffy = 0;
        fast_reset(devnr);
        serial_iec_device_state[devnr].timeout = 0;
        memset(&serial_iec_device_state[devnr].st, 0, 15);
    }
}


void serial_iec_device_disable(unsigned int devnr)
{
    if (!serial_iec_device_inited) {
        return;
    }

    if (serial_iec_device_state[devnr].enabled) {
#if IEC_DEVICE_DEBUG > 0
        log_message(serial_iec_device_log,
                    "serial_iec_device_disable(%i)", devnr);
#endif
        iecbus_device_write(devnr, (uint8_t)(IECBUS_DEVICE_WRITE_CLK | IECBUS_DEVICE_WRITE_DATA));
        serial_iec_device_state[devnr].enabled = 0;
        fast_reset(devnr);
        serial_iec_device_state[devnr].timeout = 0;
    }
}


void serial_iec_device_exec(CLOCK clk_value)
{
    unsigned int i;

    for (i = 0; i < IECBUS_NUM; i++) {
        if (serial_iec_device_state[i].enabled) {
            serial_iec_device_exec_main(i, clk_value);
        }
    }
}

/* ------------------------------------------------------------------------- */

static uint8_t serial_iec_device_st;

inline static void set_st(uint8_t b)
{
    serial_iec_device_st = b;
}

inline static uint8_t get_st(void)
{
    return serial_iec_device_st;
}

/* ------------------------------------------------------------------------- */

static double serial_iec_device_cycles_per_us = 1.0;

#define US2CYCLES(us) \
    ((long) ((((double) us) * serial_iec_device_cycles_per_us) + 0.5))

void serial_iec_device_set_machine_parameter(long cycles_per_sec)
{
    serial_iec_device_cycles_per_us = ((double) cycles_per_sec) / 1000000.0;
}

/* ------------------------------------------------------------------------- */

enum {
    P_PRE0 = 0, P_PRE1, P_PRE2,
    P_READY,
    P_EOI, P_EOIw,
    P_BIT0, P_BIT0w,
    P_BIT1, P_BIT1w,
    P_BIT2, P_BIT2w,
    P_BIT3, P_BIT3w,
    P_BIT4, P_BIT4w,
    P_BIT5, P_BIT5w,
    P_BIT6, P_BIT6w,
    P_BIT7, P_BIT7w,
    P_DONE0, P_DONE1,
    P_FRAMEERR0, P_FRAMEERR1,

    /* JiffyDOS, listening */
    J_LISTEN, J_LISTEN_READY, J_LISTEN_BYTE,
    /* JiffyDOS, talking */
    J_TALK, J_TALK_READY, J_TALK_WAIT, J_TALK_BYTE,
    /* JiffyDOS, talking to LOAD */
    J_LOAD_BLOCK, J_LOAD_START, J_LOAD_WAIT, J_LOAD_BYTE, J_LOAD_END,
    J_IDLE,

    /* fast serial */
    F_ANSWER, F_SEND,

    P_TALKING   = 0x20,
    P_LISTENING = 0x40,
    P_ATN       = 0x80
};

/* ------------------------------------------------------------------------- */

/* The JiffyDOS protocol.

   The addresses under ATN are sent as usual, but the computer waits before the
   last bit of each byte.  A drive that knows JiffyDOS answers to its address
   there with a short DATA=0.  The bytes that follow go two bits at a time, on
   CLK and DATA, at fixed times after one edge.  The times are from the JiffyDOS
   KERNAL of the C64 (901227), in cycles after the store that makes the edge:

   Computer sends (starts with CLK=1, after the drive has set DATA=1):
     11 bits 4, 5   24 bits 6, 7   35 bits 3, 1   48 bits 2, 0   (inverted)
     60 CLK=1: that was the last byte   76 CLK=0   80 reads DATA, must be 0
   Computer reads (starts with DATA=1, after the drive has set CLK=1):
     16 bits 0, 1   26 bits 2, 3   37 bits 4, 5   48 bits 6, 7
     59 CLK=0: more bytes follow, CLK=1 DATA=0: that was the last one,
        CLK=1 DATA=1: error   63 DATA=0
   LOAD reads the first two bytes like that, then talks to secondary address 1.
   The rest comes in blocks.  Before a block the drive sets CLK=1 with DATA=0,
   then DATA=1.  Each byte starts with DATA=0 from the computer:
      4 reads CLK, 0: end of the block   12 DATA=1   16, 26, 37, 48 as above
   At the end of the file the drive sets CLK=1 with DATA=1, then CLK=0.

   In each pair the first bit is on CLK, the second one on DATA.  Everything here
   happens in the middle between two of these times. */

#define JIFFY_ACTIVE 0x01       /* the computer has got our answer */
#define JIFFY_ACK    0x02       /* giving it now */
#define JIFFY_LOAD   0x04       /* sending blocks */
#define JIFFY_LAST   0x08       /* no more bytes after iec->byte */

#define JIFFY_BLOCK 254         /* LOAD looks at the STOP key between blocks */

static const uint8_t jiffy_listen_times[] = { 17, 29, 41, 54, 68, 72, 100 };
static const uint8_t jiffy_talk_times[] = { 10, 21, 31, 42, 53, 90 };

#define LINES_BOTH (IECBUS_DEVICE_WRITE_CLK | IECBUS_DEVICE_WRITE_DATA)

static void jiffy_lines(unsigned int devnr, int clk, int data)
{
    iecbus_device_write(devnr, (uint8_t)((clk ? IECBUS_DEVICE_WRITE_CLK : 0)
                                         | (data ? IECBUS_DEVICE_WRITE_DATA : 0)));
}

/* Gets the next byte into iec->byte.  Returns 0 if there is none. */
static int jiffy_fetch(unsigned int devnr, serial_iec_device_state_t *iec)
{
    uint8_t *st = &iec->st[iec->secondary & 0x0f];

    set_st(*st);
    iec->byte = serial_iec_bus_read(devnr, iec->secondary, set_st);
    *st = get_st();
    if (*st == 0x40) {
        iec->jiffy |= JIFFY_LAST;
        *st = 0;
        return 1;
    }
    return *st == 0;
}

/* One step.  Returns 0 if it has to wait. */
static int jiffy_step(unsigned int devnr, serial_iec_device_state_t *iec, CLOCK clk_value)
{
    uint8_t bus = iecbus_device_read();
    int clk = (bus & IECBUS_DEVICE_READ_CLK) != 0;
    int data = (bus & IECBUS_DEVICE_READ_DATA) != 0;
    uint8_t *st = &iec->st[iec->secondary & 0x0f];
    const uint8_t *times = (iec->state == J_LISTEN_BYTE) ? jiffy_listen_times : jiffy_talk_times;

    switch (iec->state) {
        case J_LISTEN:
            /* DATA=0 is on.  CLK has to be 0 before it can start a byte. */
            if (clk || clk_value < iec->timeout) {
                return 0;
            }
            jiffy_lines(devnr, 1, 1);
            iec->state = J_LISTEN_READY;
            return 1;
        case J_LISTEN_READY:
            if (!clk) {
                return 0;
            }
            iec->jiffy_sync = clk_value;
            iec->jiffy_step = 0;
            iec->byte = 0;
            iec->state = J_LISTEN_BYTE;
            return 1;
        case J_TALK:
            /* the computer sets CLK=1, then we get it */
            if (!clk) {
                return 0;
            }
            jiffy_lines(devnr, 0, 1);
            iec->timeout = clk_value + (CLOCK)US2CYCLES(80);
            iec->state = (iec->jiffy & JIFFY_LOAD) ? J_LOAD_BLOCK : J_TALK_READY;
            return 1;
        case J_TALK_READY:
            if (data || clk_value < iec->timeout) {
                return 0;
            }
            jiffy_lines(devnr, 1, 1);
            iec->state = J_TALK_WAIT;
            return 1;
        case J_TALK_WAIT:
            if (!data) {
                return 0;
            }
            if (!jiffy_fetch(devnr, iec)) {
                /* CLK=1 and DATA=1 at the end of the byte mean an error */
                iec->state = J_IDLE;
                return 1;
            }
            iec->jiffy_sync = clk_value;
            iec->jiffy_step = 0;
            iec->state = J_TALK_BYTE;
            return 1;
        case J_LOAD_BLOCK:
            /* the computer sets DATA=1 when it is ready for a block */
            if (!data || clk_value < iec->timeout) {
                return 0;
            }
            if (!(iec->jiffy & JIFFY_LAST) && jiffy_fetch(devnr, iec)) {
                iec->jiffy_count = JIFFY_BLOCK;
                jiffy_lines(devnr, 1, 0);
                iec->timeout = clk_value + (CLOCK)US2CYCLES(40);
                iec->state = J_LOAD_START;
            } else {
                jiffy_lines(devnr, 1, 1);
                iec->timeout = clk_value + (CLOCK)US2CYCLES(100);
                iec->state = J_LOAD_END;
            }
            return 1;
        case J_LOAD_START:
            if (clk_value < iec->timeout) {
                return 0;
            }
            jiffy_lines(devnr, 1, 1);
            iec->state = J_LOAD_WAIT;
            return 1;
        case J_LOAD_WAIT:
            if (data) {
                return 0;
            }
            iec->jiffy_sync = clk_value;
            iec->jiffy_step = 0;
            if (iec->jiffy_count == 0) {
                iec->timeout = clk_value + (CLOCK)US2CYCLES(60);
                iec->state = J_LOAD_BLOCK;
            } else {
                iec->state = J_LOAD_BYTE;
            }
            return 1;
        case J_LOAD_END:
            if (clk_value < iec->timeout) {
                return 0;
            }
            jiffy_lines(devnr, 0, 1);
            iec->state = J_IDLE;
            return 1;
        case J_LISTEN_BYTE:
        case J_TALK_BYTE:
        case J_LOAD_BYTE:
            if (clk_value < iec->jiffy_sync + (CLOCK)US2CYCLES(times[iec->jiffy_step])) {
                return 0;
            }
            if (iec->state != J_LISTEN_BYTE) {
                /* A bad line can keep the computer from looking until now.  Then
                   it still has to see the lines of step 4. */
                if (iec->jiffy_step > 4 && clk_value < iec->timeout) {
                    return 0;
                }
                iec->timeout = clk_value + (CLOCK)US2CYCLES(30);
            }
            break;
        default:
            return 0;
    }

    /* the steps of a byte */
    if (iec->state == J_LISTEN_BYTE) {
        static const uint8_t bits[4][2] = { { 0x10, 0x20 }, { 0x40, 0x80 }, { 0x08, 0x02 }, { 0x04, 0x01 } };

        switch (iec->jiffy_step) {
            case 0:
            case 1:
            case 2:
            case 3:
                iec->byte |= (clk ? 0 : bits[iec->jiffy_step][0]) | (data ? 0 : bits[iec->jiffy_step][1]);
                break;
            case 4:
                /* CLK=1 here means EOI, nothing needs it */
                set_st(*st);
                serial_iec_bus_write(devnr, iec->secondary, iec->byte, set_st);
                *st = get_st();
                break;
            case 5:
                if (*st != 0) {
                    /* no answer tells the computer about the error */
                    iec->state = J_IDLE;
                    return 1;
                }
                jiffy_lines(devnr, 1, 0);
                break;
            default:
                iec->timeout = clk_value;
                iec->state = J_LISTEN;
                break;
        }
    } else {
        switch (iec->jiffy_step) {
            case 0:
            case 1:
            case 2:
            case 3:
                jiffy_lines(devnr, (iec->byte >> (2 * iec->jiffy_step)) & 1, (iec->byte >> (2 * iec->jiffy_step)) & 2);
                break;
            case 4:
                if (iec->state == J_LOAD_BYTE) {
                    iec->jiffy_count--;
                    if (iec->jiffy_count > 0 && ((iec->jiffy & JIFFY_LAST) || !jiffy_fetch(devnr, iec))) {
                        iec->jiffy |= JIFFY_LAST;
                        iec->jiffy_count = 0;
                    }
                    jiffy_lines(devnr, iec->jiffy_count > 0, 1);
                    iec->state = J_LOAD_WAIT;
                } else if (iec->jiffy & JIFFY_LAST) {
                    jiffy_lines(devnr, 1, 0);
                } else {
                    jiffy_lines(devnr, 0, 1);
                }
                break;
            default:
                if (iec->jiffy & JIFFY_LAST) {
                    jiffy_lines(devnr, 1, 1);
                    iec->state = J_IDLE;
                } else {
                    iec->timeout = clk_value;
                    iec->state = J_TALK_READY;
                }
                break;
        }
    }
    iec->jiffy_step++;
    return 1;
}

/* ------------------------------------------------------------------------- */

/* Fast serial and burst, as between a C128 and a 1571.

   The computer sends a byte over the fast lines (SRQ is their clock) just
   before it sets ATN=0.  A fast drive sends one back after its address, before
   it sets DATA=1 for the next byte.  From then on the bytes that are not under
   ATN go over the fast lines, but with the handshake of the slow protocol:

   Computer sends: instead of the eight bits after CLK=0 comes the fast byte,
     the drive answers with DATA=0.
   Computer reads: the drive sets CLK=0 and sends the fast byte, the computer
     answers with DATA=0.

   Burst is what the command "U0" starts.  After UNLISTEN every change of CLK
   from the computer asks for one byte.  LOAD uses U0 + $1F + name, the answer is

     $00 + 254 bytes            a block, more follow
     $1F + count + the bytes    the last one.  If it is the first one as well,
                                the two bytes of the address are not counted
     $02                        file not found, other values: other errors

   LOAD waits for the byte in the CIA and doesn't look at the bus, so an alarm
   has to send it.  The other burst commands are for sectors, which a directory
   hasn't got: they get an error.

   In the emulation a fast byte arrives all at once. */

#define FAST_HOST   0x01        /* fast byte from the computer, ATN comes next */
#define FAST_ACTIVE 0x02        /* the computer that has set ATN=0 is a fast one */
#define FAST_ANSWER 0x04        /* and has our answer */

/* burst */
enum {
    B_OFF = 0,
    B_START,                    /* wait for CLK=1 */
    B_WAIT,                     /* wait for a change of CLK */
    B_SEND                      /* the alarm is going to send a byte */
};

/* command channel */
enum {
    CMD_START = 0,              /* may still become U0 + burst command */
    CMD_OTHER,
    CMD_BURST
};

#define BURST_BLOCK 254

/* the units that have fast lines (as DRIVE_UNIT_MIN and _MAX) */
#define FAST_UNIT_MIN 8
#define FAST_UNIT_MAX 11

static int is_fast_unit(unsigned int devnr)
{
    return devnr >= FAST_UNIT_MIN && devnr <= FAST_UNIT_MAX;
}

static void fast_send(unsigned int devnr, uint8_t data)
{
    /* the drive that was here before may have left it at input */
    iec_fast_drive_direction(1, devnr - FAST_UNIT_MIN);
    iec_fast_drive_write(data, devnr - FAST_UNIT_MIN);
}

static void burst_stop(unsigned int devnr)
{
    serial_iec_device_state_t *iec = &(serial_iec_device_state[devnr]);

    if (iec->alarm != NULL) {
        alarm_unset(iec->alarm);
    }
    iec->burst = B_OFF;
    if (iec->burst_file) {
        iec->burst_file = 0;
        set_st(0);
        serial_iec_bus_untalk(devnr, 0x60, set_st);
        set_st(0);
        serial_iec_bus_close(devnr, 0xe0, set_st);
        iec->st[0] = 0;
    }
}

static void fast_reset(unsigned int devnr)
{
    serial_iec_device_state_t *iec = &(serial_iec_device_state[devnr]);

    if (iec->alarm != NULL) {
        alarm_unset(iec->alarm);
    }
    iec->fast = 0;
    iec->burst = B_OFF;
    iec->burst_file = 0;
    iec->cmd_state = CMD_START;
    iec->cmd_len = 0;
}

/* Puts the next block of the file into iec->out */
static void burst_fill(unsigned int devnr, serial_iec_device_state_t *iec, int first)
{
    uint8_t data[BURST_BLOCK];
    unsigned int n = 0;

    while (n < BURST_BLOCK && !iec->burst_last) {
        uint8_t byte;

        set_st(0);
        byte = serial_iec_bus_read(devnr, 0x60, set_st);
        if (get_st() != 0) {
            iec->burst_last = 1;
        }
        if (get_st() == 0 || get_st() == 0x40) {
            data[n++] = byte;
        }
    }

    iec->out_pos = 0;
    iec->out_len = 0;
    if (first && n < 3) {
        /* LOAD would wait for 256 bytes if the count were 0 */
        iec->out[iec->out_len++] = (n == 0) ? 0x02 : 0x0f;
        return;
    }
    if (iec->burst_last) {
        iec->out[iec->out_len++] = 0x1f;
        iec->out[iec->out_len++] = (uint8_t)(first ? n - 2 : n);
    } else {
        iec->out[iec->out_len++] = 0x00;
    }
    memcpy(iec->out + iec->out_len, data, n);
    iec->out_len += n;
}

/* The command is complete: U0 + command + name */
static void burst_begin(unsigned int devnr, serial_iec_device_state_t *iec)
{
    unsigned int i;

    burst_stop(devnr);
    if ((iec->cmd[2] & 0x1f) == 0x1f) {
        set_st(0);
        serial_iec_bus_open(devnr, 0xf0, set_st);
        for (i = 3; i < iec->cmd_len; i++) {
            serial_iec_bus_write(devnr, 0xf0, iec->cmd[i], set_st);
        }
        serial_iec_bus_unlisten(devnr, 0xf0, set_st);
        iec->burst_file = 1;
        iec->burst_last = (get_st() != 0);
        if (!iec->burst_last) {
            serial_iec_bus_talk(devnr, 0x60, set_st);
        }
        burst_fill(devnr, iec, 1);
    } else {
        iec->out[0] = 0x0f;     /* no disk */
        iec->out_len = 1;
        iec->out_pos = 0;
        iec->burst_last = 1;
    }
    iec->burst = B_START;
}

static void burst_step(unsigned int devnr, serial_iec_device_state_t *iec, CLOCK clk_value);

static void burst_alarm(CLOCK offset, void *data)
{
    unsigned int devnr = vice_ptr_to_uint(data);
    serial_iec_device_state_t *iec = &(serial_iec_device_state[devnr]);

    alarm_unset(iec->alarm);
    if (iec->burst != B_SEND) {
        return;
    }
    fast_send(devnr, iec->out[iec->out_pos++]);
    iec->burst = B_WAIT;
    if (iec->out_pos >= iec->out_len) {
        if (iec->burst_last) {
            burst_stop(devnr);
            return;
        }
        burst_fill(devnr, iec, 0);
    }
    burst_step(devnr, iec, maincpu_clk);
}

static void burst_step(unsigned int devnr, serial_iec_device_state_t *iec, CLOCK clk_value)
{
    uint8_t clk = (iecbus_device_read() & IECBUS_DEVICE_READ_CLK) ? 1 : 0;

    if (iec->burst == B_START && clk) {
        iec->burst_clk = clk;
        iec->burst = B_WAIT;
    } else if (iec->burst == B_WAIT && clk != iec->burst_clk) {
        iec->burst_clk = clk;
        iec->burst = B_SEND;
        if (iec->alarm == NULL) {
            iec->alarm = alarm_new(maincpu_alarm_context, "BurstDevice",
                                   burst_alarm, vice_uint_to_ptr(devnr));
        }
        /* a 1571 needs about as long for the eight bits */
        alarm_set(iec->alarm, clk_value + (CLOCK)US2CYCLES(50));
    }
}

/* Is it a burst command that we answer?  The utility commands (U0>...) go to
   the backend, and so do those that write: they wait for data, not for us. */
static int is_burst_command(uint8_t cmd)
{
    if ((cmd & 0x1f) == 0x1f) {
        return 1;
    }
    return !(cmd & 0x10) && ((cmd & 0x0e) == 0x00 || (cmd & 0x0e) == 0x04 || (cmd & 0x0e) == 0x0a);
}

/* Passes on what has been kept back */
static void command_flush(unsigned int devnr, serial_iec_device_state_t *iec)
{
    unsigned int i;

    for (i = 0; i < iec->cmd_len; i++) {
        serial_iec_bus_write(devnr, iec->secondary, iec->cmd[i], set_st);
    }
    iec->cmd_len = 0;
}

/* A byte for the backend.  The command channel keeps U0 back until it is clear
   which command it is. */
static void device_write(unsigned int devnr, serial_iec_device_state_t *iec, uint8_t byte)
{
    if ((iec->fast & FAST_ACTIVE) && (iec->secondary & 0x0f) == 0x0f && iec->cmd_state != CMD_OTHER) {
        if (iec->cmd_state == CMD_START) {
            static const uint8_t u0[2] = { 0x55, 0x30 };

            if (iec->cmd_len < 2 ? byte != u0[iec->cmd_len] : !is_burst_command(byte)) {
                iec->cmd_state = CMD_OTHER;
                command_flush(devnr, iec);
                serial_iec_bus_write(devnr, iec->secondary, byte, set_st);
                return;
            }
            if (iec->cmd_len == 2) {
                iec->cmd_state = CMD_BURST;
            }
        }
        if (iec->cmd_len < sizeof iec->cmd) {
            iec->cmd[iec->cmd_len++] = byte;
        }
        return;
    }
    serial_iec_bus_write(devnr, iec->secondary, byte, set_st);
}

static void receive_byte(unsigned int devnr, serial_iec_device_state_t *iec)
{
    /* We are currently listening for data
       => pass received byte on to the upper level */
#if IEC_DEVICE_DEBUG > 1
    log_message(serial_iec_device_log,
                "device %i received 0x%02x (%c) on channel %i",
                devnr, iec->byte,
                isprint((unsigned char)iec->byte) ? iec->byte : '.',
                iec->secondary & 0x0f);
#endif
    set_st(iec->st[iec->secondary & 0x0f]);
    device_write(devnr, iec, iec->byte);
    iec->st[iec->secondary & 0x0f] = get_st();

    if (iec->st[iec->secondary & 0x0f] != 0) {
        /* there was an error during iec_bus_write => stop
           listening.  This will signal
           an error condition to the sender */
        iec->state = P_DONE0;
    } else {
        /* Acknowledge frame by setting DATA=0 */
        iecbus_device_write(devnr,
                            (uint8_t)IECBUS_DEVICE_WRITE_CLK);

        /* repeat from P_PRE2 (we know that CLK=0 so no
           need to go to P_PRE1) */
        iec->state = P_PRE2;
    }
}

/* The computer has sent a byte over the fast lines */
void serial_iec_device_fast_byte(uint8_t data, CLOCK clk_value)
{
    unsigned int i;

    for (i = 0; i < IECBUS_NUM; i++) {
        serial_iec_device_state_t *iec = &(serial_iec_device_state[i]);

        if (!iec->enabled || !is_fast_unit(i)) {
            continue;
        }
        /* the computer may have changed CLK since we were here */
        serial_iec_device_exec_main(i, clk_value);
        if ((iec->fast & FAST_ACTIVE) && (iec->flags & P_LISTENING) && !(iec->flags & P_ATN)
            && iec->state == P_BIT0) {
            iec->byte = data;
            receive_byte(i, iec);
        } else {
            iec->fast |= FAST_HOST;
        }
    }
}

/* ------------------------------------------------------------------------- */

/* The computer has just changed the bus: the bytes are timed from here */
void serial_iec_device_bus_changed(CLOCK clk_value)
{
    unsigned int i;

    for (i = 0; i < IECBUS_NUM; i++) {
        serial_iec_device_state_t *iec = &(serial_iec_device_state[i]);

        if (iec->enabled && (iec->jiffy & JIFFY_ACTIVE) && !(iec->flags & P_ATN)
            && (iecbus_device_read() & IECBUS_DEVICE_READ_ATN)
            && (iec->state == J_LISTEN_READY || iec->state == J_TALK_WAIT || iec->state == J_LOAD_WAIT)) {
            jiffy_step(i, iec, clk_value);
        } else if (iec->enabled && iec->burst != B_OFF && !(iec->flags & P_ATN)
                   && (iecbus_device_read() & IECBUS_DEVICE_READ_ATN)) {
            burst_step(i, iec, clk_value);
        }
    }
}

/* ------------------------------------------------------------------------- */

static void serial_iec_device_exec_main(unsigned int devnr, CLOCK clk_value)
{
    uint8_t bus;
    serial_iec_device_state_t *iec = &(serial_iec_device_state[devnr]);

    /* read bus */
    bus = iecbus_device_read();

#if IEC_DEVICE_DEBUG > 4
    log_message(serial_iec_device_log,
                "serial_iec_device_exec_main(%u, %u) F=%i, S=%i, ATN=%i CLK=%i DTA=%i",
                devnr, clk_value, iec->flags, iec->state,
                (bus & IECBUS_DEVICE_READ_ATN) ? 1 : 0,
                (bus & IECBUS_DEVICE_READ_CLK) ? 1 : 0,
                (bus & IECBUS_DEVICE_READ_DATA) ? 1 : 0);
#endif

    if (!(iec->flags & P_ATN) && !(bus & IECBUS_DEVICE_READ_ATN)) {
        /* falling flank on ATN (bus master addressing all devices) */
        iec->state = P_PRE0;
        iec->flags |= P_ATN;
        iec->jiffy = 0;
        iec->fast = (iec->fast & FAST_HOST) ? FAST_ACTIVE : 0;
        burst_stop(devnr);
        iec->primary = 0;
        iec->secondary_prev = iec->secondary;
        iec->secondary = 0;
        iec->timeout = clk_value + (CLOCK)US2CYCLES(100);

        /* set DATA=0 ("I am here").  If nobody on the bus does this within 1ms,
           busmaster will assume that "Device not present" */
        iecbus_device_write(devnr, (uint8_t)(IECBUS_DEVICE_WRITE_CLK));
    } else if ((iec->flags & P_ATN) && (bus & IECBUS_DEVICE_READ_ATN)) {
        /* rising flank on ATN (bus master finished addressing all devices) */
        iec->flags &= ~P_ATN;

        if ((iec->jiffy & JIFFY_ACTIVE) && iec->primary == 0x40 + devnr && iec->secondary == 0x61) {
            /* the rest of the file that LOAD has opened on channel 0 */
            iec->jiffy |= JIFFY_LOAD;
            iec->secondary = 0x60;
        }

        if ((iec->primary == 0x20 + devnr) || (iec->primary == 0x40 + devnr)) {
            if ((iec->secondary & 0xf0) == 0x60) {
                switch (iec->primary & 0xf0) {
                    case 0x20:
                        serial_iec_bus_listen(devnr, iec->secondary, set_st);
                        break;
                    case 0x40:
                        serial_iec_bus_talk(devnr, iec->secondary, set_st);
                        break;
                }
            } else if ((iec->secondary & 0xf0) == 0xe0) {
                set_st(0);
                serial_iec_bus_close(devnr, iec->secondary, set_st);
                iec->st[iec->secondary & 0x0f] = get_st();
            } else if ((iec->secondary & 0xf0) == 0xf0) {
                /* iec_bus_open() will not actually open the file (since we
                   don't have a filename yet) but just set things up so that
                   the characters passed to iec_bus_write() before the next
                   call to iec_bus_unlisten()will be interpreted as the
                   filename.
                   The file will actually be opened during the next call to
                   iec_bus_unlisten() */
                set_st(0);
                serial_iec_bus_open(devnr, iec->secondary, set_st);
                iec->st[iec->secondary & 0x0f] = get_st();
            }

            if (iec->primary == 0x20 + devnr) {
                /* we were told to listen */
                iec->flags &= ~P_TALKING;

                /* st!=0 means that the previous OPEN command failed, i.e. we
                   could not open a file for writing.  In that case, ignore
                   the "LISTEN" request which will signal the error to the
                   sender */

                if (iec->st[iec->secondary & 0x0f] == 0) {
                    iec->flags |= P_LISTENING;
                    iec->state = P_PRE1;
                    iec->cmd_state = CMD_START;
                    iec->cmd_len = 0;
                    if (iec->jiffy & JIFFY_ACTIVE) {
                        iec->state = J_LISTEN;
                        iec->timeout = clk_value + (CLOCK)US2CYCLES(100);
                    }
#if IEC_DEVICE_DEBUG > 3
                    log_message(serial_iec_device_log,
                                "device %i start listening", devnr);
#endif
                }

                /* set DATA=0 ("I am here") */
                iecbus_device_write(devnr, (uint8_t)IECBUS_DEVICE_WRITE_CLK);
            } else if (iec->primary == 0x40 + devnr) {
                /* we were told to talk */
                iec->flags &= ~P_LISTENING;
                iec->flags |= P_TALKING;
                iec->state = (iec->jiffy & JIFFY_ACTIVE) ? J_TALK : P_PRE0;
#if IEC_DEVICE_DEBUG > 3
                log_message(serial_iec_device_log,
                            "device %i start talking", devnr);
#endif
            }
        } else if ((iec->primary == 0x3f) && (iec->flags & P_LISTENING)) {
            /* all devices were told to stop listening */
            iec->flags &= ~P_LISTENING;
#if IEC_DEVICE_DEBUG > 3
            log_message(serial_iec_device_log,
                        "device %i stop listening", devnr);
#endif

            /* if this is an UNLISTEN that followed an OPEN (0x2_ 0xf_), then
               iec_bus_unlisten will try to open the file with the filename that
               was received in between the OPEN and now.  If the file cannot be
               opened, it will set st != 0. */
            set_st(iec->st[iec->secondary_prev & 0x0f]);
            if (iec->cmd_state != CMD_BURST && iec->cmd_len > 0) {
                /* just "U" or "U0" */
                iec->secondary = iec->secondary_prev;
                command_flush(devnr, iec);
            }
            serial_iec_bus_unlisten(devnr, iec->secondary_prev, set_st);
            iec->st[iec->secondary_prev & 0x0f] = get_st();
            if (iec->cmd_state == CMD_BURST) {
                burst_begin(devnr, iec);
            }
            iec->cmd_state = CMD_START;
            iec->cmd_len = 0;
        } else if (iec->primary == 0x5f && (iec->flags & P_TALKING)) {
            /* all devices were told to stop talking */
            serial_iec_bus_untalk(devnr, iec->secondary_prev, set_st);
            iec->flags &= ~P_TALKING;
#if IEC_DEVICE_DEBUG > 3
            log_message(serial_iec_device_log, "device %i stop talking", devnr);
#endif
        }

        if (!(iec->flags & (P_LISTENING | P_TALKING))) {
            /* we're neither listening nor talking => make sure we're not
               holding DATA  or CLOCK line to 0 */
            iecbus_device_write(devnr, (uint8_t)(IECBUS_DEVICE_WRITE_CLK | IECBUS_DEVICE_WRITE_DATA));
        }
    }

    if ((iec->jiffy & JIFFY_ACTIVE) && !(iec->flags & P_ATN)) {
        if (iec->flags & (P_LISTENING | P_TALKING)) {
            while (jiffy_step(devnr, iec, clk_value)) {
            }
        }
        return;
    }

    if (iec->burst != B_OFF && !(iec->flags & P_ATN)) {
        burst_step(devnr, iec, clk_value);
        return;
    }

    if (iec->flags & (P_ATN | P_LISTENING)) {
        /* we are either under ATN or in "listening" mode */

        switch (iec->state) {
            case P_PRE0:
                /* ignore anything that happens during first 100us after falling
                   flank on ATN (other devices may have been sending and need
                   some time to set CLK=1) */
                if (clk_value >= iec->timeout) {
                    iec->state = P_PRE1;
                }
                break;
            case P_PRE1:
                /* make sure CLK=0 so we actually detect a rising flank in
                   state P_PRE2 */
                if (!(bus & IECBUS_DEVICE_READ_CLK)) {
                    iec->state = P_PRE2;
                }
                break;
            case P_PRE2:
                /* wait for rising flank on CLK ("ready-to-send") */
                if ((bus & IECBUS_DEVICE_READ_CLK) && (iec->fast & (FAST_ACTIVE | FAST_ANSWER)) == FAST_ACTIVE
                    && is_fast_unit(devnr)
                    && (iec->primary == 0x20 + devnr || iec->primary == 0x40 + devnr)) {
                    /* tell the computer that we are fast, too.  It looks for
                       that until we set DATA=1 */
                    iec->fast |= FAST_ANSWER;
                    fast_send(devnr, 0);
                    iec->timeout = clk_value + (CLOCK)US2CYCLES(50);
                    iec->state = F_ANSWER;
                } else if (bus & IECBUS_DEVICE_READ_CLK) {
                    /* react by setting DATA=1 ("ready-for-data") */
                    iecbus_device_write(devnr, (uint8_t)(IECBUS_DEVICE_WRITE_CLK
                                                      | IECBUS_DEVICE_WRITE_DATA));
                    iec->timeout = clk_value + (CLOCK)US2CYCLES(200);
                    iec->state = P_READY;
                }
                break;
            case F_ANSWER:
                if (clk_value >= iec->timeout) {
                    iecbus_device_write(devnr, (uint8_t)LINES_BOTH);
                    iec->timeout = clk_value + (CLOCK)US2CYCLES(200);
                    iec->state = P_READY;
                }
                break;
            case P_READY:
                if (!(bus & IECBUS_DEVICE_READ_CLK)) {
                    /* sender set CLK=0, is about to send first bit */
                    iec->state = P_BIT0;
                } else if (!(iec->flags & P_ATN)
                           && (clk_value >= iec->timeout)) {
                    /* sender did not set CLK=0 within 200us after we set DATA=1
                       => it is signaling EOI (not so if we are under ATN)
                       acknowledge we received it by setting DATA=0 for 60us */
#if IEC_DEVICE_DEBUG > 3
                    log_message(serial_iec_device_log,
                                "device %i got EOI on channel %i",
                                devnr, iec->secondary & 0x0f);
#endif
                    iecbus_device_write(devnr, (uint8_t)IECBUS_DEVICE_WRITE_CLK);
                    iec->state = P_EOI;
                    iec->timeout = clk_value + (CLOCK)US2CYCLES(60);
                }
                break;
            case P_EOI:
                if (clk_value >= iec->timeout) {
                    /* Set DATA back to 1 and wait for sender to set CLK=0 */
                    iecbus_device_write(devnr, (uint8_t)(IECBUS_DEVICE_WRITE_CLK
                                                      | IECBUS_DEVICE_WRITE_DATA));
                    iec->state = P_EOIw;
                }
                break;
            case P_EOIw:
                if (!(bus & IECBUS_DEVICE_READ_CLK)) {
                    /* sender set CLK=0, is about to send first bit */
                    iec->state = P_BIT0;
                }
                break;
            case P_BIT0:
            case P_BIT1:
            case P_BIT2:
            case P_BIT3:
            case P_BIT4:
            case P_BIT5:
            case P_BIT6:
            case P_BIT7:
                if (bus & IECBUS_DEVICE_READ_CLK) {
                    /* sender set CLK=1, signaling that the DATA line
                    represents a valid bit */
                    uint8_t bit = 1 << ((uint8_t)(iec->state - P_BIT0) / 2);
                    iec->byte = (iec->byte & ~bit)
                                | ((bus & IECBUS_DEVICE_READ_DATA) ? bit : 0);

                    /* go to associated P_BIT(n)w state, waiting for sender to
                       set CLK=0 */
                    iec->state++;
                } else if (iec->state == P_BIT7 && (iec->flags & P_ATN) && iec->primary == 0) {
                    /* JiffyDOS waits here for an answer from the drive it calls */
                    if (iec->jiffy & JIFFY_ACK) {
                        if (clk_value >= iec->timeout) {
                            iec->jiffy = JIFFY_ACTIVE;
                            iec->fast = 0;
                            iecbus_device_write(devnr, (uint8_t)LINES_BOTH);
                        }
                    } else if (!(iec->jiffy & JIFFY_ACTIVE) && clk_value >= iec->timeout
                               && ((iec->byte & 0x7f) == 0x20 + devnr || (iec->byte & 0x7f) == 0x40 + devnr)) {
                        iec->jiffy = JIFFY_ACK;
                        iec->timeout = clk_value + (CLOCK)US2CYCLES(80);
                        iecbus_device_write(devnr, (uint8_t)IECBUS_DEVICE_WRITE_CLK);
                    }
                }
                break;
            case P_BIT0w:
            case P_BIT1w:
            case P_BIT2w:
            case P_BIT3w:
            case P_BIT4w:
            case P_BIT5w:
            case P_BIT6w:
                if (!(bus & IECBUS_DEVICE_READ_CLK)) {
                    /* sender set CLK=0. go to P_BIT(n+1) state to receive
                       next bit */
                    iec->state++;
                    iec->timeout = clk_value + (CLOCK)US2CYCLES(200);
                }
                break;
            case P_BIT7w:
                if (!(bus & IECBUS_DEVICE_READ_CLK)) {
                    /* sender set CLK=0 and this was the last bit */
#if IEC_DEVICE_DEBUG > 2
                    log_message(serial_iec_device_log,
                                "device %i received : 0x%02x (%c)",
                                devnr, iec->byte,
                                isprint((unsigned char)iec->byte) ? iec->byte : '.');
#endif
                    if (iec->flags & P_ATN) {
                        /* We are currently receiving under ATN.  Store first
                           two bytes received
                           (contain primary and secondary address) */
                        if (iec->primary == 0) {
                            iec->primary = iec->byte;
                        } else if (iec->secondary == 0) {
                            iec->secondary = iec->byte;
                        }

                        if (iec->primary != 0x3f && iec->primary != 0x5f
                            && (((unsigned int)iec->primary & 0x1f) != devnr)) {
                            /* This is NOT a UNLISTEN (0x3f) or UNTALK (0x5f)
                               command and the primary address is not ours =>
                               Don't acknowledge the frame and stop listening.
                               If all devices on the bus do this, the busmaster
                               knows that "Device not present" */
                            iec->state = P_DONE0;
                        } else {
                            /* Acknowledge frame by setting DATA=0 */
                            iecbus_device_write(devnr,
                                                (uint8_t)IECBUS_DEVICE_WRITE_CLK);

                            /* repeat from P_PRE2 (we know that CLK=0 so
                               no need to go to P_PRE1) */
                            iec->state = P_PRE2;
                        }
                    } else if (iec->flags & P_LISTENING) {
                        receive_byte(devnr, iec);
                    }
                }
                break;
            case P_DONE0:
                /* we're just waiting for the busmaster to set ATN back to 1 */
                break;
        }
    } else if (iec->flags & P_TALKING) {
        /* we are in "talking" mode */
        switch (iec->state) {
            case P_PRE0:
                if (bus & IECBUS_DEVICE_READ_CLK) {
                    /* busmaster set CLK=1 (and before that should have set
                       DATA=0) we are getting ready for role reversal.
                       Set CLK=0, DATA=1 */
                    iecbus_device_write(devnr, (uint8_t)IECBUS_DEVICE_WRITE_DATA);
                    iec->state = P_PRE1;
                    iec->timeout = clk_value + (CLOCK)US2CYCLES(80);
                }
                break;
            case P_PRE1:
                if (clk_value >= iec->timeout) {
                    /* signal "ready-to-send" (CLK=1) */
                    iecbus_device_write(devnr, (uint8_t)(IECBUS_DEVICE_WRITE_CLK
                                                      | IECBUS_DEVICE_WRITE_DATA));
                    iec->state = P_READY;
                }
                /*
                 * This break used to be inside the if(), but since code further
                 * up has the break like this in a P_PRE1 case, I think this
                 * is the proper place. -- Compyx
                 */
                break;
            case P_READY:
                if (bus & IECBUS_DEVICE_READ_DATA) {
                    /* receiver signaled "ready-for-data" (DATA=1) */

                    set_st(iec->st[iec->secondary & 0x0f]);
                    iec->byte = serial_iec_bus_read(devnr, iec->secondary, set_st);
                    iec->st[iec->secondary & 0x0f] = get_st();

                    if (iec->st[iec->secondary & 0x0f] == 0) {
                        /* at least two bytes left to send.
                           Go on to send first bit. */
                        iec->state = P_BIT0;

                        /* no need to wait before sending the first bit */
                        iec->timeout = clk_value;
                    } else if (iec->st[iec->secondary & 0x0f] == 0x40) {
                        /* only this byte left to send => signal EOI by
                           keeping CLK=1 */
#if IEC_DEVICE_DEBUG > 3
                        log_message(serial_iec_device_log,
                                    "device %i signaling EOI on channel %i",
                                    devnr, iec->secondary & 0x0f);
#endif
                        iec->state = P_EOI;
                    } else {
                        /* There was some kind of error, we have nothing to
                           send.  Just stop talking and wait for ATN.
                           (This will produce a "File not found" when
                           loading) */
                        iec->flags &= ~P_TALKING;
                    }
                }
                break;
            case P_EOI:
                if (!(bus & IECBUS_DEVICE_READ_DATA)) {
                    /* receiver set DATA=0, first part of acknowledging the
                        EOI */
                    iec->state = P_EOIw;
                }
                break;
            case P_EOIw:
                if (bus & IECBUS_DEVICE_READ_DATA) {
                    /* receiver set DATA=1, final part of acknowledging the EOI.
                       Go on to send first bit */
                    iec->state = P_BIT0;

                    /* no need to wait before sending the first bit */
                    iec->timeout = clk_value;
                }
                break;
            case P_BIT0:
            case P_BIT1:
            case P_BIT2:
            case P_BIT3:
            case P_BIT4:
            case P_BIT5:
            case P_BIT6:
            case P_BIT7:
                if (iec->state == P_BIT0 && (iec->fast & FAST_ANSWER)) {
                    /* the fast byte instead of the bits */
                    iecbus_device_write(devnr, (uint8_t)IECBUS_DEVICE_WRITE_DATA);
                    iec->timeout = clk_value + (CLOCK)US2CYCLES(50);
                    iec->state = F_SEND;
                } else if (clk_value >= iec->timeout) {
                    /* 60us have passed since we set CLK=1 to signal "data
                       valid" for the previous bit.
                       Pull CLK=0 and put next bit out on DATA. */
                    int bit = 1 << ((iec->state - P_BIT0) / 2);
                    iecbus_device_write(devnr, (uint8_t)((iec->byte & bit)
                                                      ? IECBUS_DEVICE_WRITE_DATA : 0));

                    /* go to associated P_BIT(n)w state */
                    iec->timeout = clk_value + (CLOCK)US2CYCLES(60);
                    iec->state++;
                }
                break;
            case P_BIT0w:
            case P_BIT1w:
            case P_BIT2w:
            case P_BIT3w:
            case P_BIT4w:
            case P_BIT5w:
            case P_BIT6w:
            case P_BIT7w:
                if (clk_value >= iec->timeout) {
                    /* 60us have passed since we pulled CLK=0 and put the
                       current bit on DATA.
                       set CLK=1, keeping data as it is (this signals "data
                       valid" to the receiver) */
                    if (bus & IECBUS_DEVICE_READ_DATA) {
                        iecbus_device_write(devnr,
                                            (uint8_t)(IECBUS_DEVICE_WRITE_CLK
                                                   | IECBUS_DEVICE_WRITE_DATA));
                    } else {
                        iecbus_device_write(devnr,
                                            (uint8_t)(IECBUS_DEVICE_WRITE_CLK));
                    }

                    /* go to associated P_BIT(n+1) state to send the next bit.
                       If this was the final bit then next state is P_DONE0 */
                    iec->timeout = clk_value + (CLOCK)US2CYCLES(60);
                    iec->state++;
                }
                break;
            case F_SEND:
                if (clk_value >= iec->timeout) {
                    fast_send(devnr, iec->byte);
                    iec->timeout = clk_value + (CLOCK)US2CYCLES(1000);
                    iec->state = P_DONE1;
                }
                break;
            case P_DONE0:
                if (clk_value >= iec->timeout) {
                    /* 60us have passed since we set CLK=1 to signal "data
                       valid" for the final bit.
                       Pull CLK=0 and set DATA=1.
                       This prepares for the receiver acknowledgement. */
                    iecbus_device_write(devnr, (uint8_t)IECBUS_DEVICE_WRITE_DATA);
                    iec->timeout = clk_value + (CLOCK)US2CYCLES(1000);
                    iec->state = P_DONE1;
                }
                break;
            case P_DONE1:
                if (!(bus & IECBUS_DEVICE_READ_DATA)) {
                    /* Receiver set DATA=0, acknowledging the frame */
#if IEC_DEVICE_DEBUG > 1
                    log_message(serial_iec_device_log,
                                "device %i sent 0x%02x (%c) on channel %i",
                                devnr, iec->byte,
                                isprint((unsigned char)iec->byte) ? iec->byte : '.',
                                iec->secondary & 0x0f);
#endif
                    if (iec->st[iec->secondary & 0x0f] == 0x40) {
                        /* This was the last byte => stop talking.
                           This leaves us waiting for ATN. */
                        iec->flags &= ~P_TALKING;
                        iec->st[iec->secondary & 0x0f] = 0;

                        /* Release the CLOCK line to 1 */
                        iecbus_device_write(devnr,
                                            (uint8_t)(IECBUS_DEVICE_WRITE_CLK
                                                   | IECBUS_DEVICE_WRITE_DATA));
                    } else {
                        /* There is at least one more byte to send
                           Start over from P_PRE1 */
                        iec->timeout = clk_value;
                        iec->state = P_PRE1;
                    }
                } else if (clk_value >= iec->timeout) {
                    /* We didn't receive an acknowledgement within 1ms.
                       Set CLOCK=0 and after 100us back to CLOCK=1 */
#if IEC_DEVICE_DEBUG > 3
                    log_message(serial_iec_device_log,
                                "device %i got NACK on channel %i",
                                devnr, iec->secondary & 0x0f);
#endif
                    iecbus_device_write(devnr, (uint8_t)(IECBUS_DEVICE_WRITE_CLK
                                                      | IECBUS_DEVICE_WRITE_DATA));
                    iec->timeout = clk_value + (CLOCK)US2CYCLES(100);
                    iec->state = P_FRAMEERR0;
                }
                break;
            case P_FRAMEERR0:
                if (clk_value >= iec->timeout) {
                    /* finished 1-0-1 sequence of CLOCK signal to acknowledge
                       the frame-error.  Now wait for sender to set DATA=0 so
                       we can continue. */
                    iecbus_device_write(devnr, (uint8_t)IECBUS_DEVICE_WRITE_DATA);
                    iec->state = P_FRAMEERR1;
                }
                break;
            case P_FRAMEERR1:
                if (!(bus & IECBUS_DEVICE_READ_DATA)) {
                    /* sender set DATA=0, we can retry to send the byte */
                    iec->timeout = clk_value;
                    iec->state = P_PRE1;
                }
                break;
        }
    }
}
