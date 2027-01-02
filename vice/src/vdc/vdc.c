/*
 * vdc.c - MOS 8563 (VDC) emulation.
 *
 * Written by
 *  Markus Brenner <markus@brenner.de>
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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "alarm.h"
#include "lib.h"
#include "log.h"
#include "machine.h"
#include "maincpu.h"
#include "raster.h"
#include "raster-canvas.h"
#include "raster-line.h"
#include "raster-modes.h"
#include "resources.h"
#include "screenshot.h"
#include "snapshot.h"
#include "types.h"
#include "vdc-cmdline-options.h"
#include "vdc-color.h"
#include "vdc-draw.h"
#include "vdc-mem.h"
#include "vdc-resources.h"
#include "vdc-snapshot.h"
#include "vdc.h"
#include "vdctypes.h"
#include "video.h"
#include "videoarch.h"
#include "viewport.h"

vdc_t vdc;

static void vdc_raster_draw_alarm_handler(CLOCK offset, void *data);

/* A line is drawn when it begins. If a register that changes the picture is written while the line is on its way,
   the rest of it is drawn again. */
#define LATE_CHANGES    16

static struct {
    int valid;                  /* the line can be drawn again */
    unsigned int line;          /* its number */
    int blank;                  /* `blank_this_line' for it */
    int late_count;             /* changes at the end of this line, that show in the next one: */
    int late_x[LATE_CHANGES];   /* up to this pixel there ... */
    int late_reg[LATE_CHANGES]; /* ... this register ... */
    uint8_t late_value[LATE_CHANGES];   /* ... still has this value */
} drawn;

/* return pixel aspect ratio for current video mode
 * Based on http://codebase64.com/doku.php?id=base:pixel_aspect_ratio
   ..but modified for VDC timing with VDC pixel clock of 16MHz.
 * For a PAL signal with square pixels you need a pixel clock of 14.75MHz
   so that means that the ratio is 14.75 / 16 = 0.921875
 * For a NTSC signal with square pixels you need a pixel clock of 12.2727MHz
   so that means that the ratio is 12.2727 / 16 = 0.76704375
 * The article above compensates for the VIC-II's not quite standard line
   frequency but that is not necessary here as the VDC produces exact PAL & NTSC
   line frequency of 64us & 63.5us respectively with default kernal values.
 * NOTE if we were not using Stretch_Vertically by default we could be halving
   the value here to achieve the correct aspect naturally..
*/
static float vdc_get_pixel_aspect(void)
{
    int video;
    resources_get_int("MachineVideoStandard", &video);
    switch (video) {
        case MACHINE_SYNC_PAL:
        case MACHINE_SYNC_PALN:
            return 0.92187500f;
        case MACHINE_SYNC_NTSC:
        case MACHINE_SYNC_NTSCOLD:
            return 0.76704375f;
        default:
            return 1.0f;
    }
}

/* return type of monitor used for current video mode */
static int vdc_get_crt_type(void)
{
    return VIDEO_CRT_TYPE_RGB;
}

static void vdc_set_geometry(void)
{
    raster_t *raster;
    unsigned int screen_width, screen_height;
    /* unsigned int first_displayed_line, last_displayed_line; */
    unsigned int screen_xpix; /*, screen_ypix; */
    unsigned int border_width;  /* border_height, */
    /* unsigned int vdc_25row_start_line, vdc_25row_stop_line; */
    /* unsigned int displayed_width, displayed_height; */
    unsigned int vdc_80col_start_pixel, vdc_80col_stop_pixel;

    raster = &vdc.raster;
    /* total visible pixels including border(s) - constants defined in vdctypes.h */
    screen_width = VDC_SCREEN_WIDTH;    /* 856 */
     /* was 288 - maximum number of raster lines visible on a PAL system. also
      * the same as old winvice      VDC_SCREEN_HEIGHT;    312 */
    screen_height = vdc.canvas_height;

    screen_xpix = vdc.screen_xpix;

    border_width = vdc.border_width;

    vdc_80col_start_pixel = border_width;
    vdc_80col_stop_pixel = vdc_80col_start_pixel + vdc.charwidth * vdc.screen_text_cols;
    if (vdc_80col_stop_pixel >= VDC_SCREEN_WIDTH) {
        vdc_80col_stop_pixel = VDC_SCREEN_WIDTH -1; /* clamp or segfault in raster-line.c */
    }

/*
printf("SH: %03i SW: %03i\n", screen_height, screen_width);
printf("YP: %03i XP: %03i\n", screen_ypix, screen_xpix);
printf("DH: %03i DW: %03i\n", displayed_height, displayed_width);
printf("BH: %03i BW: %03i\n", border_height, border_width);
printf("SA: %03i SO: %03i\n", vdc_25row_start_line, vdc_25row_stop_line);
printf("LD: %03i FD: %03i\n", last_displayed_line, first_displayed_line);
*/

    raster->display_ystart = 1; /* This bit defines the foreground, i.e. non-border parts of the screen */
    raster->display_ystop = 1024;   /* Set to max height, this stuff is all handled internally, we don't need raster getting in the way */
    raster->display_xstart = vdc_80col_start_pixel;
    raster->display_xstop = vdc_80col_stop_pixel;

    raster_set_geometry(raster,
                        screen_width, screen_height,  /* canvas - physically displayed width/height, ie size of visible window */
                        screen_width, 1024,        /* width/height of virtual screen - FIXME we should make the width 1024 as well but the xsync code interacts with this the wrong way */
                        screen_xpix, screen_height,   /* size of the foreground area (pixels) */
                        VDC_SCREEN_MAX_TEXTCOLS, 256,  /* size of the foreground area (characters) */
                        border_width, 0, /* gfx_pos_x/y - position of visible screen in virtual coords */
                        0,  /* gfx_area_moves */
                        /* These 2 only seem to affect the size of media files, e.g. screenshots or video recordings */
                        0,   /* 1st line of virtual screen physically visible */
                        screen_height -1,    /* last line physically visible */
                        0, 0); /* extra off screen border left / right */

    raster->geometry->pixel_aspect_ratio = vdc_get_pixel_aspect();
    raster->geometry->char_pixel_width = vdc.charwidth;
    raster->viewport->crt_type = vdc_get_crt_type();
}

static void vdc_invalidate_cache(raster_t *raster, unsigned int screen_height)
{
    raster_new_cache(raster, screen_height);
}

static int init_raster(void)
{
    raster_t *raster;

    raster = &vdc.raster;

    raster->sprite_status = NULL;
    raster_line_changes_init(raster);

    if (raster_init(raster, VDC_NUM_VMODES) < 0) {
        return -1;
    }

    raster_modes_set_idle_mode(raster->modes, VDC_IDLE_MODE);
    resources_touch("VDCVideoCache");

    vdc_set_geometry();

    if (vdc_color_update_palette(vdc.raster.canvas) < 0) {
        log_error(vdc.log, "Cannot load palette.");
        return -1;
    }

    if (raster_realize(raster) < 0) {
        return -1;
    }

    raster->border_color = 0;

    /* FIXME: this seems to be the only way to disable cache on VDC.
       The GUI (at least on win32) doesn't let you do it */
    /* raster->cache_enabled = 0; */  /* Force disable cache for testing non-cache mode */

    return 0;
}

/* Initialize the VDC emulation. */
raster_t *vdc_init(void)
{
    vdc.initialized = 0;

    vdc.log = log_open("VDC");

    vdc.raster_draw_alarm = alarm_new(maincpu_alarm_context, "VdcRasterDraw",
                                      vdc_raster_draw_alarm_handler, NULL);

    vdc_powerup();

    if (init_raster() < 0) {
        return NULL;
    }

    vdc.force_resize = 0;
    vdc.force_repaint = 0;

    vdc_draw_init();

    vdc.initialized = 1;

    /*vdc_set_geometry();*/
    resources_touch("VDCDoubleSize");

    return &vdc.raster;
}

struct video_canvas_s *vdc_get_canvas(void)
{
    return vdc.raster.canvas;
}


/* the next line begins so many 1/65536 cycles after its alarm */
static unsigned int next_line_accu = 0;

static void vdc_set_next_alarm(CLOCK offset)
{
    unsigned int next_alarm;

    next_line_accu += vdc.xsync_increment;
    next_alarm = next_line_accu >> 16;
    next_line_accu -= (next_alarm << 16);

    /* Set the next draw event. */
    alarm_set(vdc.raster_draw_alarm, maincpu_clk + (CLOCK)next_alarm - offset);
}

static void vdc_update_geometry(void)
{   /* This sets things based on registers:  2, 6, 9
    it sets vdc.screenheight
                last_displayed_line
                screen_textlines
                screen_ypix
                screen_text_cols
                hsync_shift
                border_width    */

    int hsync;

    /* Leave this fixed so the window isn't getting constantly resized */
    vdc.screen_height = VDC_SCREEN_HEIGHT;

    vdc.last_displayed_line = MIN(VDC_LAST_DISPLAYED_LINE, vdc.screen_height - 1);

    /* TODO get rid of this if/when it we don't need it anymore..  */
/*     printf("BH:%1i 0:%02X 1:%02X 2:%02X 3:%02X 4:%02X 5:%02X 6:%02X 7:%02X 9:%02X 22:%02X 24:%02X 25:%02X 26:%02X\n",
        vdc.border_height, vdc.regs[0], vdc.regs[1], vdc.regs[2], vdc.regs[3], vdc.regs[4], (vdc.regs[5] & 0x1f), vdc.regs[6], vdc.regs[7], vdc.regs[9] & 0x1f, vdc.regs[22], vdc.regs[24], vdc.regs[25], vdc.regs[26] );
*/

    vdc.screen_textlines = vdc.regs[6];

    vdc.screen_ypix = vdc.regs[6] * ((vdc.regs[9] & 0x1f) + 1);

    if (vdc.regs[1] >= 6 && vdc.regs[1] <= VDC_SCREEN_MAX_TEXTCOLS && vdc.regs[1] < vdc.regs[0]) {
        vdc.screen_text_cols = vdc.regs[1];
    } else if (vdc.regs[1] < 6) {
        vdc.screen_text_cols = 6;
    } else if (vdc.regs[1] >= vdc.regs[0] && vdc.regs[0] > 0) { /* Make sure screen_text_cols doesn't get negative */
        vdc.screen_text_cols = vdc.regs[0] - 1; /* don't try to display more characters than are in the whole row */
        if (vdc.screen_text_cols > VDC_SCREEN_MAX_TEXTCOLS) {   /* Clamp to maximum */
            vdc.screen_text_cols = VDC_SCREEN_MAX_TEXTCOLS;
        }
    } else {
        vdc.screen_text_cols = VDC_SCREEN_MAX_TEXTCOLS;
    }

    /* FIXME: this seems to have semi-randomly selected constants... */
    if(vdc.regs[25] & 0x10) { /* double pixel a.k.a 40column mode */
        hsync = 62 * 16            /* 992 */
            - vdc.regs[2] * vdc.charwidth;       /* default (55) - 880 = 112 */
    } else { /* 80 column mode */
        hsync = 116 * 8            /* 928 */
            - vdc.regs[2] * vdc.charwidth;       /* default (102) - 816 = 112 */
    }
    /* FIXME sync / left border calculation should probably be something like:
        Total Width: (127+1) * 8 = 1024     - Hsync Pos: 102 * 8 = 816    - Hsync width: 9 * 8 = 72    = 136 (17 chars)
        e.g. hsync = (vdc.regs[0] + 1) * vdc.charwidth - vdc.regs[2] * vdc.charwidth - (vdc.regs[3] & 0x0F) * vdc.charwidth; */
    /* FIXME: It's potentially valid for the active display area to start off the left (or right) of the display,
        because the VDC can put the horizontal sync anywhere. But we can't really emulate that (yet) without things crashing. */
    if (hsync < 0) {
            hsync = 0;
    }
    vdc.hsync_shift = hsync;

    /* clamp the display within the right edge of the screen */
    if ((vdc.screen_text_cols * vdc.charwidth) > VDC_SCREEN_WIDTH ) {
        /* bounds check so we don't wind up with a "negative unsigned" hsync_shift (i.e. a massive value) which then causes a segfault in vdc-draw.. */
        vdc.hsync_shift = 0;
    } else if (vdc.hsync_shift + (vdc.screen_text_cols * vdc.charwidth) > VDC_SCREEN_WIDTH ) {
        vdc.hsync_shift = VDC_SCREEN_WIDTH - (vdc.screen_text_cols * vdc.charwidth);
    }
    vdc.iborder_width = vdc.hsync_shift;
    vdc.border_width = vdc.iborder_width + vdc.v0xscroll;

    vdc.update_geometry = 0;
}


/* Reset the VDC chip */
void vdc_reset(void)
{
    int video;
    if (vdc.initialized) {
        raster_reset(&vdc.raster);
    }
    drawn.valid = 0;
    drawn.late_count = 0;

    vdc.frame_counter = 0;
    vdc.screen_text_cols = VDC_SCREEN_MAX_TEXTCOLS;
    vdc.xsmooth = 7;
    vdc.regs[0] = 126;
    vdc.regs[1] = 102;
    vdc.xchars_total = vdc.regs[0] + 1;
    vdc_calculate_xsync();
    vdc.regs[4] = 39;
    vdc.regs[5] = 0;
    vdc.regs[6] = 25;
    vdc.regs[8] = 0;
    vdc.interlaced = 0;
    vdc.regs[9] = vdc.raster_ycounter_max = 7;
    vdc.regs[22] = 0x78;
    vdc.regs[27] = vdc.skip_after_line = 0;
    vdc.v0xscroll = 0;
    vdc.charwidth = 8;
    vdc.attribute_offset = 0;
    vdc.border_height = 59;
    vdc.bytes_per_char = 16;
    vdc.light_pen.x = vdc.light_pen.y = vdc.light_pen.triggered = vdc.light_pen.line_low = 0;
    vdc_slots_reset();

    /* set reasonable defaults depending on video standard */
    resources_get_int("MachineVideoStandard", &video);
    switch (video) {
        case MACHINE_SYNC_NTSC:
        case MACHINE_SYNC_NTSCOLD:
            vdc.canvas_height = 240;    /* default visible raster lines on NTSC */
            vdc.vsync_height = 21;  /* height of the vsync area in NTSC is ~21 raster lines */
            break;
        case MACHINE_SYNC_PAL:
        case MACHINE_SYNC_PALN:
        default:
            vdc.canvas_height = 288;    /* default visible raster lines on PAL */
            vdc.vsync_height = 25;  /* height of the vsync area in PAL is ~25 raster lines */
    }
    vdc_update_geometry();
    vdc_set_next_alarm((CLOCK)0);
}

/* This _should_ put the VDC in the same state as powerup */
void vdc_powerup(void)
{
    /* Setup the VDC's ram with a 0xff00ff00.. pattern */
    unsigned int i;
    uint8_t v = 0xff;
    for (i = 0; i < sizeof(vdc.ram); i++) {
        vdc.ram[i] = v;
        v ^= 0xff;
    }
    memset(vdc.regs, 0, sizeof(vdc.regs));
    vdc.mem_counter = 0;
    vdc.mem_counter_inc = 0;

    vdc.screen_xpix = VDC_SCREEN_XPIX;
    vdc.first_displayed_line = VDC_FIRST_DISPLAYED_LINE;
    vdc.last_displayed_line = VDC_LAST_DISPLAYED_LINE;

    vdc_reset();
}



/* ---------------------------------------------------------------------*/

/* Trigger the light pen.  */
void vdc_trigger_light_pen(CLOCK mclk)
{
    vdc.light_pen.triggered = 1;
    vdc.regs[16] = vdc.light_pen.y;
    vdc.regs[17] = vdc.light_pen.x;
}

/* A line is reg#0 + 1 characters of the width in reg#22 (measured on an 8563 with 32 to 256 characters
   of 6 to 30 pixels) */
static double vdc_pixels_per_line(void)
{
    unsigned int pixels = vdc.xchars_total * vdc.charwidth;

    /* less than about 8 cycles per line would only make the emulation slow */
    return (double)((pixels < 128) ? 128 : pixels);
}

/* Calculate lightpen pulse time based on x/y */
CLOCK vdc_lightpen_timing(int x, int y)
{
    CLOCK pulse_time;

    double vdc_cycles_per_line, host_cycles_per_second;
    host_cycles_per_second = (double)machine_get_cycles_per_second();
    vdc_cycles_per_line = vdc_pixels_per_line()
                          * host_cycles_per_second / VDC_DOT_CLOCK;

    /* FIXME - this doesn't work properly.. */
    pulse_time = maincpu_clk;
    pulse_time += (CLOCK)((x / 8) + (y * vdc_cycles_per_line));

    /* Figure out what values should go into the registers when triggered */
    vdc.light_pen.y = (y - (int)vdc.first_displayed_line - 1) / ((int)(vdc.regs[9] & 0x1f) + 1);
    if (vdc.light_pen.y < 0) {
        vdc.light_pen.y += vdc.regs[4] + 1;
    }
    vdc.light_pen.x = (x - vdc.border_width) / ((vdc.regs[22] >> 4) + 1) + 22;
    return pulse_time;
}

/* ---------------------------------------------------------------------*/

/* Set the memory pointers according to the values in the registers. */
void vdc_update_memory_ptrs(unsigned int cycle)
{
    /* FIXME: use it or lose it */
}


/*
 * Temporarily disabled due to annoying compiler warnings
 */
#if 0
static void vdc_increment_memory_pointer(void)
{
    vdc.mem_counter_inc = vdc.screen_text_cols;
    if (vdc.raster.ycounter >= vdc.raster_ycounter_max) {
        vdc.mem_counter += vdc.mem_counter_inc + vdc.skip_after_line;
    }

    vdc.raster.ycounter = (vdc.raster.ycounter + 1)
                          % (vdc.raster_ycounter_max + 1);

    vdc.bitmap_counter += vdc.mem_counter_inc + vdc.skip_after_line;
}

static void vdc_increment_memory_pointer_interlace_bitmap(void)
{   /* This is identical to above (and should remain so), we just don't increment the bitmap pointer */
    vdc.mem_counter_inc = vdc.screen_text_cols;
    if (vdc.raster.ycounter >= vdc.raster_ycounter_max) {
        vdc.mem_counter += vdc.mem_counter_inc + vdc.skip_after_line;
    }
    vdc.raster.ycounter = (vdc.raster.ycounter + 1)
                          % (vdc.raster_ycounter_max + 1);
}
#endif

static void vdc_set_video_mode(void)
{
    vdc.raster.video_mode = (vdc.regs[25] & 0x80)
                            ? VDC_BITMAP_MODE : VDC_TEXT_MODE;

    if (vdc.draw_counter_y > (unsigned int)(vdc.regs[9] & 0x1f)) {
        vdc.raster.video_mode = VDC_IDLE_MODE;
    }
}


/* Where the next picture starts in memory. Measured on an 8563 in 80 settings,
   text, bitmap and attributes.

   Normally the VDC goes back to the start addresses after the last displayed row.
   If it never gets there (R6 > R4), each picture goes on where the one before it
   ended, R4 rows further, and the picture rolls.

   There is a special case when all rows are displayed up to the last one (R6 = R4)
   without separate extra lines after it (R5 = 0 or R5 = R9) and nothing is
   scrolled. With R5 = R9 the picture goes on, too, but interlaced only every second
   field does: the one that shows the even lines of its first row. Interlaced
   pictures with own memory for each field depend on it. */
static int vdc_last_row_is_special(void)
{
    return vdc.regs[6] == vdc.regs[4]
           && ((vdc.regs[5] & 0x1f) == 0 || (vdc.regs[5] & 0x1f) == (vdc.regs[9] & 0x1f))
           && (vdc.regs[24] & 0x1f) == 0;
}

static int vdc_next_picture_continues(void)
{
    if (vdc.regs[6] > vdc.regs[4]) {
        return 1;
    }
    return vdc_last_row_is_special()
           && (vdc.regs[5] & 0x1f) != 0
           && (!vdc.interlaced || ((vdc.frame_counter ^ vdc.regs[9]) & 1));
}

/* lines of the bitmap that the smooth scrolling skipped at the top of this picture */
static int bitmap_lines_skipped = 0;

/* interlaced: this field begins so many lines later in the bitmap */
static int bitmap_lines_more = 0;


/* Redraw the current raster line. */
/* This was mostly re-written from scratch in May-June 2019 by Strobe to develop,
 and then correctly emulate the VDC101 demo which uses a new raster split technique
 that forces the VDC to display multiple frames as if they are one frame.
 The old code assumed a mostly static screen and couldn't cope.
 The new code is intended to function a bit more like the VDC does internally
 (or at least how we think it does).. */
/* The light pen's row and line at the start of a frame */
void vdc_pen_row_start(uint8_t *row, unsigned int *y)
{
    *row = 0;
    *y = vdc.regs[24] & 0x1F;
    if (vdc.interlaced & vdc.frame_counter) {
        *y = (*y + 1) % ((vdc.regs[9] & 0x1F) + 1);
    }
}

/* The next line. If the scroll is larger than reg#9 the line counter wraps at 32 first (measured on an 8563) */
void vdc_pen_row_next(uint8_t *row, unsigned int *y)
{
    if (*y == (vdc.regs[9] & 0x1Fu) || (*y + vdc.interlaced) == (vdc.regs[9] & 0x1Fu)) {
        *y = ~(*y ^ vdc.regs[9]) & vdc.interlaced;
        (*row)++;
    } else {
        *y = (*y + 1 + vdc.interlaced) & 0x1F;
    }
}

/* Draws a part of the last line again: from pixel `x' on, or (`before') what is left of it. In the border everything is
   one character and 3 pixels further left than in the text (measured on an 8563) */
static void draw_again(int x, int before)
{
    static uint8_t keep[VDC_SCREEN_WIDTH * 2];
    raster_t *raster = &vdc.raster;
    unsigned int current_line = raster->current_line;
    unsigned int cached_lines = raster->num_cached_lines;
    int dont_cache = raster->dont_cache;
    int blank = raster->blank_this_line;
    int width = (int)raster->geometry->screen_size.width;
    int border_x = x - (int)vdc.charwidth - 3 * (int)vdc.charwidth / 8;
    int text = (int)vdc.border_width;
    int text_end = text + vdc.regs[1] * (int)vdc.charwidth;
    int i;

    if (!drawn.valid || width > (int)sizeof(keep) || (before ? x <= 0 : border_x >= width)) {
        return;
    }
    raster->current_line = drawn.line;
    raster->blank_this_line = drawn.blank;
    raster->cache[drawn.line].is_dirty = 1;
    raster_draw_buffer_ptr_update(raster);
    memcpy(keep, raster->draw_buffer_ptr, width);
    raster_line_emulate(raster);
    for (i = 0; i < width; i++) {
        int is_new = i >= ((i >= text && i < text_end) ? x : border_x);

        if (is_new == before) {
            raster->draw_buffer_ptr[i] = keep[i];
        }
    }
    /* the next frame has to draw it, even if nothing else changes */
    raster->cache[drawn.line].is_dirty = 1;

    raster->current_line = current_line;
    raster->num_cached_lines = cached_lines;
    raster->dont_cache = dont_cache;
    raster->blank_this_line = blank;
}

/* What follows from the registers that can change within a line */
static void set_from_registers(void)
{
    vdc.raster.border_color = vdc.regs[26] & 0x0f;
    vdc.chargen_adr = (vdc.regs[28] << 8) & 0xe000;
#ifdef ALLOW_UNALIGNED_ACCESS
    if (vdc.revision == VDC_REVISION_0) {
        vdc.v0xscroll = vdc.regs[25] & 0x0f;
        vdc.xsmooth = (vdc.regs[22] >> 4) & 0x0f;
    } else {
        vdc.v0xscroll = 0;
        vdc.xsmooth = vdc.regs[25] & 0x0f;
    }
    vdc.border_width = vdc.iborder_width + vdc.v0xscroll;
#endif
    if (vdc.raster.video_mode != VDC_IDLE_MODE) {
        vdc_set_video_mode();
    }
}

static void draw_line(void)
{
    raster_t *raster = &vdc.raster;

    drawn.line = raster->current_line;
    drawn.blank = raster->blank_this_line;
    /* (the last line of the buffer would end the frame again) */
    drawn.valid = drawn.line < raster->geometry->screen_size.height - 1;
    raster_line_emulate(raster);

    /* what the last line's late changes leave as it was, the last one first */
    if (drawn.late_count) {
        uint8_t regs[sizeof(vdc.regs)];
        unsigned int mode = raster->video_mode;

        memcpy(regs, vdc.regs, sizeof(regs));
        while (drawn.late_count) {
            drawn.late_count--;
            vdc.regs[drawn.late_reg[drawn.late_count]] = drawn.late_value[drawn.late_count];
            set_from_registers();
            draw_again(drawn.late_x[drawn.late_count], 1);
        }
        memcpy(vdc.regs, regs, sizeof(regs));
        set_from_registers();
        raster->video_mode = mode;
    }
}

/* Register `reg' (22, 24, 25, 26 or 28), which had the value `old', has changed the picture from pixel `x' of the current line on.
   `next_x' is the same place, counted in the next line */
void vdc_line_changed(int x, int next_x, int reg, uint8_t old)
{
    if (next_x <= 0) {
        set_from_registers();
        draw_again(x, 0);
    } else if (drawn.late_count < LATE_CHANGES) {
        drawn.late_x[drawn.late_count] = next_x;
        drawn.late_reg[drawn.late_count] = reg;
        drawn.late_value[drawn.late_count++] = old;
    }
}

/* The VDC's own counters, all measured on an 8563.

   The characters and the bitmap have one address counter, the attributes have another one. A row begins with the
   buffers changing places: one is on the screen, and the other one gets the characters and attributes of the next row
   while the first line of the row is on its way (vdc_slots_...() know when). Only that moves the counters on, by R1 and
   R27; in bitmap mode the first counter goes on after every line. What the mode doesn't need isn't fetched: the buffer
   keeps what it had, and its counter stays.

   The row below the picture begins like the others, but it takes the start addresses first, when it begins to fetch
   (that is for the first row of the next picture). What isn't fetched there gets its start address later: a bitmap
   when the next picture begins. */
static struct {
    unsigned int address[2];    /* the counters: characters or bitmap from vdc.screen_adr on, attributes from vdc.attribute_adr */
    int at_start[2];            /* the start address is still to be taken */
    unsigned int origin[2][2];  /* where buffer 0 and 1 have their characters and attributes from */
    unsigned int place[2];      /* where the next one goes in the buffer */
    struct {
        uint8_t *byte;
        uint8_t value;
    } before[2];                /* what the last two (the newest first) replaced there */
} next_fetch;

/* A buffer has so many places. After the last one it goes on in the middle */
#define BUFFER_PLACES   82
#define BUFFER_MIDDLE   41

/* The bitmap in the current line */
static struct {
    int active;                 /* this is a line of a picture */
    int done;                   /* its display part is over */
    int bitmap;
    int skip_noted;     /* R27 wasn't 0 where the display part ended, -1: not there yet */
} this_line;

/* The rest of a row is empty after its line R23: R23 is compared one line before that one, all the time */
static struct {
    unsigned int next_y;        /* the line after this one is compared with R23 */
    int hit;                    /* they were the same in this line, ... */
    int last_hit;               /* ... in the last one */
} height;

static struct {
    int hit;                    /* the next line is the last one of a row, or was at some moment */
    int now;                    /* this one is */
    int over;                   /* the one before it was: the next row is fetched */
    unsigned int this_y;        /* the number of this line, as it was compared */
} row_end;

static void take_start_address(int which)
{
    next_fetch.at_start[which] = 0;
    next_fetch.address[which] = 0;
    if (which == 0) {
        vdc.screen_adr = ((vdc.regs[12] << 8) | vdc.regs[13]) & vdc.vdc_address_mask;
    } else {
        vdc.attribute_adr = (((vdc.regs[20] << 8) | vdc.regs[21]) + vdc.attribute_offset) & vdc.vdc_address_mask;
        vdc.attribute_offset = 0;
        if (vdc.regs[4] == 255) {   /* Fix vdcmodemania fli. FIXME we should be naturally handling the overflow/underflow that triggers this */
            vdc.attribute_adr = (vdc.attribute_adr - vdc.regs[1]) & vdc.vdc_address_mask;
        }
    }
    if (vdc.old_screen_adr != vdc.screen_adr || vdc.old_attribute_adr != vdc.attribute_adr) {
        /* the cache can't cleanly handle these changing */
        vdc.force_repaint = 1;
        vdc.old_screen_adr = vdc.screen_adr;
        vdc.old_attribute_adr = vdc.attribute_adr;
    }
}

/* In bitmap mode R27 is looked at twice: where the display part ends it is noted whether it is 0,
   and a little later its value is added. If it is 0 only then, the address still goes one further, as after a fetch; if
   it was 0 only before, one less is added.
   `slots': how far behind the end of the display part it is now, before R27 changes */
#define BITMAP_SKIP_SLOTS 2

static void note_bitmap_skip(void)
{
    if (this_line.skip_noted < 0) {
        this_line.skip_noted = vdc.skip_after_line != 0;
    }
}

static void display_ends(void);

void vdc_bitmap_skip_changes(int slots)
{
    if (this_line.active && this_line.bitmap && !this_line.done) {
        if (slots >= 0) {
            note_bitmap_skip();
        }
        if (slots >= BITMAP_SKIP_SLOTS) {
            display_ends();
        }
    }
}

/* The display part of the line is over */
static void display_ends(void)
{
    if (!this_line.done) {
        this_line.done = 1;
        if (this_line.active && this_line.bitmap) {
            unsigned int skip = vdc.skip_after_line;

            note_bitmap_skip();
            if (this_line.skip_noted != (skip != 0)) {
                skip = skip ? skip - 1 : 1;
            }
            next_fetch.address[0] = (vdc.bitmap_counter + vdc_slots_display_width() + skip) & vdc.vdc_address_mask;
        }
    }
}

/* The fetch of the next row's characters (`which' = 0) or attributes (1) begins, at `place' in the buffer that isn't on
   the screen */
void vdc_fetch_begins(int which, unsigned int place)
{
    if (which == 0) {
        display_ends();
    }
    if (next_fetch.at_start[which]) {
        take_start_address(which);
    }
    next_fetch.place[which] = place;
    next_fetch.origin[which][(vdc.attrbufdraw ^ 0x100) >> 8] = (which ? vdc.attribute_adr : vdc.screen_adr) + next_fetch.address[which] - place;
}

/* A row begins while a fetch is running. If it is the row below the picture, the rest comes from the start address */
void vdc_fetch_other_buffer(int which)
{
    if (next_fetch.at_start[which]) {
        take_start_address(which);
    }
    next_fetch.place[which] = 0;
}

/* One character or attribute of it */
void vdc_fetch_one(int which)
{
    uint8_t *buffer = (which ? vdc.attrbuf : vdc.scrnbuf) + (vdc.attrbufdraw ^ 0x100);
    unsigned int from = (which ? vdc.attribute_adr : vdc.screen_adr) + next_fetch.address[which];

    next_fetch.before[1] = next_fetch.before[0];
    next_fetch.before[0].byte = buffer + next_fetch.place[which];
    next_fetch.before[0].value = buffer[next_fetch.place[which]];
    buffer[next_fetch.place[which]++] = vdc_ram_read((uint16_t)from);
    if (next_fetch.place[which] == BUFFER_PLACES) {
        next_fetch.place[which] = BUFFER_MIDDLE;
    }
    next_fetch.address[which] = (next_fetch.address[which] + 1) & vdc.vdc_address_mask;
}

/* The last `count' (1 or 2) bytes came too late for the buffer: take them out again */
void vdc_fetch_too_late(int count)
{
    int i;

    for (i = 0; i < count; i++) {
        if (next_fetch.before[i].byte != NULL) {
            *next_fetch.before[i].byte = next_fetch.before[i].value;
        }
    }
}

/* It got all of them */
void vdc_fetch_ends(int which, unsigned int skip)
{
    next_fetch.address[which] = (next_fetch.address[which] + skip) & vdc.vdc_address_mask;
}

/* All at once, `count' of them are there already */
static void fetch_all(int which, int count)
{
    vdc_fetch_begins(which, 0);
    for (; count < (int)vdc.regs[1]; count++) {
        vdc_fetch_one(which);
    }
    /* see slots_skip() */
    vdc_fetch_ends(which, vdc.skip_after_line ? vdc.skip_after_line - 1 : 0);
}

/* The fetches of the row below the picture, all at once.
   `scrolled': the last row goes on below this line, because of smooth scrolling */
static void fetch_first_row(int scrolled)
{
    /* what the last row of the picture didn't get is dropped, but the counter isn't reset: so much less is fetched here */
    int count = vdc_slots_cancel_fetches();

    if (scrolled) {
        /* not so here: a fetch that has just begun isn't one that didn't fit. (The end scroller of "Risen from Oblivion"
           shows all its characters on a real C128) */
        count = vdc.skip_after_line ? -1 : 0;
    }
    if (!(vdc.regs[25] & 0x80)) {
        fetch_all(0, count);
        count = vdc.skip_after_line ? -1 : 0;
    }
    if (vdc.regs[25] & 0x40) {
        fetch_all(1, count);
    }
}

/* A row begins. A fetch that waits or runs goes on in the other buffer */
static void row_begins(void)
{
    vdc.scrnbufdraw ^= 0x100;
    vdc.attrbufdraw = vdc.scrnbufdraw;
    vdc.text_counter = (next_fetch.origin[0][vdc.scrnbufdraw >> 8] - vdc.screen_adr) & vdc.vdc_address_mask;
    vdc.mem_counter = (next_fetch.origin[1][vdc.attrbufdraw >> 8] - vdc.attribute_adr) & vdc.vdc_address_mask;
    vdc.row_dark = 0;
}

/* R23 has a new value, or a line begins */
void vdc_compare_height(void)
{
    unsigned int last = vdc.regs[23] & 0x1f;

    if (last >= height.next_y && last <= height.next_y + vdc.interlaced) {
        height.hit = 1;
    }
}

static int is_last_line(unsigned int y)
{
    return y == (vdc.regs[9] & 0x1fu) || y + vdc.interlaced == (vdc.regs[9] & 0x1fu);
}

/* A row's last line does two things. The next row is fetched after it: for that the number of the next line is compared
   with R9, and it is enough if they are the same at any moment (from slot ROW_COMPARE_FROM of a line until the end of the
   row is decided in the next one, see vdc-mem.c). The row ends if the line has the number R9 a few characters after its
   beginning. So a changed R9 can fetch a row more, and the one before it is never shown. `last': the value of R9 */
void vdc_compare_row_end(unsigned int last)
{
    last &= 0x1f;
    if (height.next_y == last || height.next_y + vdc.interlaced == last) {
        row_end.hit = 1;
    }
}

/* R9 has changed before the end of the row was decided in this line */
void vdc_row_end_changed(void)
{
    if (is_last_line(row_end.this_y)) {
        row_end.now = 1;
    }
    if (!vdc.vert_fine_adj) {
        vdc.row_counter_latch = is_last_line(vdc.row_counter_y);
    }
    if (vdc.draw_active && !vdc.prime_draw) {
        vdc.draw_counter_latch = is_last_line(vdc.draw_counter_y);
        height.next_y = vdc.draw_counter_latch ? 0 : (vdc.draw_counter_y + 1 + vdc.interlaced) & 0x1f;
    }
}

/* Bit 7 of R25 has changed, and the picture from column `column' of this line on */
void vdc_bitmap_changed(int column)
{
    int bitmap = !!(vdc.regs[25] & 0x80);

    if (!this_line.active || this_line.done || bitmap == this_line.bitmap) {
        return;
    }
    if (column >= (int)vdc_slots_display_width()) {
        display_ends();
        return;
    }
    if (column < 0 || !vdc.display_enable) {
        column = 0;
    }
    if (!bitmap) {
        next_fetch.address[0] = (vdc.bitmap_counter + column) & vdc.vdc_address_mask;
    } else {
        if (column > 0) {
            /* the address of the character's pixels is on the VDC's address bus, too: the counter gets both, ANDed */
            next_fetch.address[0] = (((vdc.screen_adr + next_fetch.address[0])
                                      & (vdc.chargen_adr + vdc.scrnbuf[vdc.scrnbufdraw | (column & 0x7f)] * vdc.bytes_per_char + vdc.draw_counter_y))
                                     - vdc.screen_adr) & vdc.vdc_address_mask;
        }
        vdc.bitmap_counter = (next_fetch.address[0] - column) & vdc.vdc_address_mask;
    }
    this_line.bitmap = bitmap;
}

/* The last line went on to column `columns', behind the last one that was drawn. Without an end there is no border */
static void draw_more_columns(unsigned int columns, int width)
{
    static uint32_t line[(VDC_SCREEN_WIDTH + 0x100 * 32) / 4];
    raster_t *raster = &vdc.raster;
    uint8_t *draw_buffer_ptr;
    unsigned int current_line = raster->current_line;
    unsigned int text_cols = vdc.screen_text_cols;
    unsigned int bitmap_cols = vdc.mem_counter_inc;
    int from = (int)(vdc.border_width + text_cols * vdc.charwidth);
    int to, i;

    if (columns > (width - vdc.border_width) / vdc.charwidth + 1) {
        columns = (width - vdc.border_width) / vdc.charwidth + 1;
    }
    to = (int)(vdc.border_width + columns * vdc.charwidth);
    if (to > width) {
        to = width;
    }
    if (from >= to) {
        return;
    }
    for (i = BUFFER_PLACES; i < 0x100; i++) {
        int place = BUFFER_MIDDLE + (i - BUFFER_PLACES) % (BUFFER_PLACES - BUFFER_MIDDLE);

        vdc.scrnbuf[vdc.scrnbufdraw + i] = vdc.scrnbuf[vdc.scrnbufdraw + place];
        vdc.attrbuf[vdc.attrbufdraw + i] = vdc.attrbuf[vdc.attrbufdraw + place];
    }
    draw_buffer_ptr = raster->draw_buffer_ptr;
    raster->draw_buffer_ptr = (uint8_t *)line;
    vdc.screen_text_cols = vdc.mem_counter_inc = columns;
    raster_modes_draw_line(raster->modes, raster->video_mode);
    vdc.screen_text_cols = text_cols;
    vdc.mem_counter_inc = bitmap_cols;
    raster->draw_buffer_ptr = draw_buffer_ptr;

    raster->current_line = drawn.line;
    raster_draw_buffer_ptr_update(raster);
    memcpy(raster->draw_buffer_ptr + from, (uint8_t *)line + from, to - from);
    raster->cache[drawn.line].is_dirty = 1;
    raster->current_line = current_line;
}

/* The line that was drawn last is over: what R1, R34 and R35 leave of it */
static void line_ends(void)
{
    raster_t *raster = &vdc.raster;
    unsigned int current_line = raster->current_line;
    int width = (int)raster->geometry->screen_size.width;
    int from[VDC_BLACK_SPANS], to[VDC_BLACK_SPANS];
    int count, i, text_end = width, cut_from = width;

    vdc_slots_line_ends();
    if (vdc.raster.video_mode != VDC_IDLE_MODE && vdc_slots_display_width() < vdc.screen_text_cols) {
        cut_from = (int)(vdc.border_width + vdc_slots_display_width() * vdc.charwidth);
        text_end = (int)(vdc.border_width + (vdc.screen_text_cols + 1) * vdc.charwidth);
    }
    if (drawn.valid && this_line.active && vdc.raster.video_mode != VDC_IDLE_MODE && vdc_slots_display_width() > vdc.screen_text_cols) {
        draw_more_columns(vdc_slots_display_width(), width);
    }
    display_ends();
    count = vdc_slots_black(from, to, width);
    if (!drawn.valid || (!count && cut_from >= width)) {
        return;
    }
    if (text_end > width) {
        text_end = width;
    }
    raster->current_line = drawn.line;
    raster_draw_buffer_ptr_update(raster);
    if (cut_from < text_end) {
        memset(raster->draw_buffer_ptr + cut_from, vdc.regs[26] & 0x0f, text_end - cut_from);
    }
    for (i = 0; i < count; i++) {
        memset(raster->draw_buffer_ptr + from[i], 0, to[i] - from[i]);
    }
    /* the next frame has to draw it, even if nothing else changes */
    raster->cache[drawn.line].is_dirty = 1;
    raster->current_line = current_line;
}

static void vdc_raster_draw_alarm_handler(CLOCK offset, void *data)
{
    int row_scrolled_out = 0;
    int row_is_new = 0;

    line_ends();

    vdc_pen_row_next(&vdc.pen_row, &vdc.pen_row_y);

    /*  Video signal handling section ----------------------------------------------------------------------------------------------------------*/
    if (vdc.row_counter_latch) {    /* latch is set if the previous raster line was the last of its character row */
        /* We've just drawn the last raster line of the current character row,
            so handle a new row from the video signal side:
            - restart internal counters if we've displayed a full frame
            - drawing starting e.g. pass top border
            - drawing stopping e.g. pass into bottom border
            - start or stop vsync pulse */
        vdc.row_counter_latch = 0;
        vdc.row_counter_y = ~(vdc.row_counter_y ^ vdc.regs[9]);   /* XNOR */
        vdc.row_counter_y &= vdc.interlaced;    /* always 0 if non-interlaced, otherwise keep bottom bit of above */

        /* Update the row counter because we are starting a new line */
        vdc.row_counter++;
        /* FIXME: not clamping to 8bits here so the "> vdc.regs[4]" case below catches reg#4=$FF and still shows an image. */

        /* FIXME this seems a bit messy and/or is in the wrong spot */
        /* With rows of one line the 8563 shows nothing at all, and the blank bit stays set, interlaced or not */
        if (vdc.row_counter == 1 && (vdc.regs[9] & 0x1f)) { /* we think anything visible starts on internal row 1 */
            vdc.display_enable = 1;
        }

        /* check if we are at the end of the active area, e.g. after last visible row, normally #25 */
        if (vdc.row_counter > vdc.regs[6])  {
            vdc.display_enable = 0;
            /* FIXME handle prebuffering next line here and/or in draw section */
        }

        /* Check if we've hit past the last char row and we should restart
            FIXME comparison looks wrong, probably not a > ?    */
        if (vdc.vert_fine_adj == 2 && vdc.row_counter < 256) {
            /* the end of the frame was missed: nothing until the row counter wraps */
        } else if (vdc.row_counter > (vdc.regs[4])) {
            /* FIXME handle vertical fine adjust (reg#5>0) a bit cleaner and handle edge cases */
            if (vdc.vert_fine_adj || (vdc.regs[5] & 0x1F) == 0 || (vdc.regs[5] & 0x1F) == (vdc.regs[9] & 0x1F)
                || (vdc.interlaced && (vdc.regs[5] & 0x1F) == 1 && (vdc.row_counter_y & 1))) { /* one extra line: only one field has it */
                vdc.vert_fine_adj = 0;
                vdc.row_counter = 0;
                /* we reset the raster line counter to 0, except if we are interlaced (==1) and on an odd frame */
                vdc.row_counter_y = vdc.interlaced & vdc.frame_counter;
                vdc_pen_row_start(&vdc.pen_row, &vdc.pen_row_y);
                vdc.prime_draw = 1;

                /* FIXME fall through catch in case the attribute pointers didn't latch. Probably not exactly what the chip does... */
                if (!vdc.draw_finished && vdc_next_picture_continues()) {
                    /* on with the row and the line after the last ones. Lines that smooth scrolling
                       skipped at the top and showed more at the bottom don't count */
                    if (vdc.regs[24] & 0x1f) {
                        unsigned int row = vdc.regs[1] + vdc.skip_after_line;

                        vdc.scrnbufdraw ^= 0x100;
                        vdc.attrbufdraw = vdc.scrnbufdraw;
                        next_fetch.address[0] -= (vdc.regs[25] & 0x80) ? bitmap_lines_skipped * row : row;
                        next_fetch.address[0] &= vdc.vdc_address_mask;
                        if (vdc.regs[25] & 0x40) {
                            next_fetch.address[1] = (next_fetch.address[1] - row) & vdc.vdc_address_mask;
                        }
                    }
                } else if (!vdc.draw_finished) {
                    next_fetch.at_start[0] = next_fetch.at_start[1] = 1;
                    if (!vdc_last_row_is_special()) {
                        fetch_first_row(0);
                    } /* else there is no time for it: the first row shows what follows the last one */
                }
                if (!vdc.draw_finished) {
                    vdc.draw_active = 0;
                }
                vdc.draw_finished = 1;
            } else {    /* now in vertical adjust area where things work different */
                vdc.vert_fine_adj = 1;
            }
        }

        /* check if we've hit the vsync position and should start vsync */
        if (vdc.row_counter == vdc.regs[7]) {
            vdc.vsync = 1;
            vdc.vsync_counter = 0;
/*
            printf("vdc.raster.current_line: %03u vdc.canvas_height_old: %03u ", vdc.raster.current_line, vdc.canvas_height_old);
            printf("current_line: %03u ", vdc.raster.current_line);
            printf("vdc.draw_active: %01u vdc.prime_draw: %01u ", vdc.draw_active, vdc.prime_draw);
            printf("vdc.draw_finished: %01u vdc.display_enable: %03u\n", vdc.draw_finished, vdc.display_enable);
*/
            /* Check if the screen size has changed and if it's been stable for enough frames, update the canvas size appropriately */
            if (vdc.raster.current_line != vdc.canvas_height_old) {
                vdc.canvas_height_old = vdc.raster.current_line;
                vdc.stable_size_count = 0;  /* the size changed again so reset our stable size counter back to 0 */
                /* printf("height changed! current_line: %03u \n", vdc.raster.current_line); */
            } else if (vdc.stable_size_count == 10) {   /* we've had a few frames of stable size so lock it in and resize the window */
                /* For now do a simple check of the frame size at the mid-point between PAL (288) & NTSC (240)
                    to catch NTSC <> PAL changes, until we do a proper dynamic resize.
                    FIXME: aspect ratio won't change because it's looking at MachineVideoStandard.. */
                if (vdc.raster.current_line < 264) {    /* ~ NTSC */
                    vdc.canvas_height = 240;    /* default visible raster lines on NTSC */
                    vdc.vsync_height = 21;  /* height of the vsync area in NTSC is ~21 raster lines */
                } else {    /* ~PAL */
                    vdc.canvas_height = 288;    /* default visible raster lines on PAL */
                    vdc.vsync_height = 25;  /* height of the vsync area in PAL is ~25 raster lines */
                }
                vdc.update_geometry = 1;
                vdc.stable_size_count++;
#ifdef UNUSED_CODE
                /* make sure we have a sane height and ignore if not */
                if (vdc.raster.current_line < 710) {
                    vdc.canvas_height = vdc.raster.current_line;
                    vdc.update_geometry = 1;
                } else {
                    vdc.stable_size_count = 0;  /* no thanks, reset & keep waiting. maintains current size */
                }
#endif
            } else {
                vdc.stable_size_count++;
            }
        }
    } else {
        vdc.row_counter_y += 1 + vdc.interlaced;
        vdc.row_counter_y &= 0x1F;
    }

    /* Check if this is the last raster line of the current row, and latch so */
    if (vdc.vert_fine_adj) {    /* vertical fine adjust area has a different comparison */
        if (vdc.row_counter_y == (vdc.regs[9] & 0x1F) || (vdc.row_counter_y + vdc.interlaced) == (vdc.regs[9] & 0x1F)) {
            /* reg#5 > reg#9: a row ends before the extra lines do, and the VDC misses the end of the frame.
               It goes on until the row counter wraps: 256 rows (measured on an 8563) */
            vdc.row_counter_latch = 1;
            vdc.vert_fine_adj = 2;
        } else if (vdc.vert_fine_adj == 1 && vdc.row_counter_y + 1 + vdc.interlaced >= (vdc.regs[5] & 0x1F)) {
            /* there are as many extra lines as reg#5 says (interlaced: half of them) */
            vdc.row_counter_latch = 1;
        }
    } else {    /* normal case, compare with reg #9 */
        if (vdc.row_counter_y == (vdc.regs[9] & 0x1F) || (vdc.row_counter_y + vdc.interlaced) == (vdc.regs[9] & 0x1F)) {
            vdc.row_counter_latch = 1;
        }
    }

    /* Handle if we are in vertical sync pulse */
    if (vdc.vsync) {
        vdc.vsync_counter++;
        /* Check if we are now out of the pulse == at first visible raster line, and reset the raster to the top of the screen if so */
        if (vdc.vsync_counter > vdc.vsync_height) { /* 25 for PAL, 21 for NTSC seems to be about right # of raster lines the vsync consumes on a C= monitor, and is official PAL spec */
            vdc.vsync = 0;
            /* printf("vdc.raster.current_line: %03u vdc.canvas_height_old: %03u ", vdc.raster.current_line, vdc.canvas_height_old); */

            /* This SEEMS to work to reset the raster to 0, based on ted.c, but maybe there is something else needed?
                FIXME handle cleanup of remainder of visible raster lines below the reset point somewhere somehow */
            vdc.raster.current_line = 0;
            raster_canvas_handle_end_of_frame(&vdc.raster);

            vdc.frame_counter++;    /* As far as the frame counter is concerned, we are now on a new frame */

            if (vdc.interlaced) {
                /* the lines of a field are even or odd from its first row on: if that began
                   during the sync pulse already, it was still in the frame before */
                vdc.raster.canvas->videoconfig->interlace_field = (vdc.frame_counter ^ (vdc.row_counter < vdc.regs[7])) & 1;
            } else {
                vdc.raster.canvas->videoconfig->interlace_field = 0;
            }

            if (vdc.regs[24] & 0x20) {
                vdc.attribute_blink = vdc.frame_counter & 16;
            } else {
                vdc.attribute_blink = vdc.frame_counter & 8;
            }

            /* FIXME I doubt all this is required any more: */
            if (vdc.update_geometry) {
                vdc_update_geometry();
                vdc.force_resize = 1;
                vdc.force_repaint = 1;
                /* Screen height has changed, so do not invalidate cache with
                   the new value.  It will be recreated by resize anyway.  */
                vdc.force_cache_flush = 0;
            } else {
                if (vdc.force_cache_flush) {
                    vdc_invalidate_cache(&vdc.raster, vdc.screen_height);
                    vdc.force_cache_flush = 0;
                }
            }
            if (vdc.force_resize) {
                if (vdc.initialized) {
                    vdc_set_geometry();
                    raster_mode_change();
                }
                vdc.force_resize = 0;
            }
            if (vdc.force_repaint) {
                vdc.force_repaint = 0;
                raster_force_repaint(&vdc.raster);
            }
            /* The 'are we drawing or not' section further down handles restarting
                drawing if we're past the sync but we should still be drawing */
        }
    }
    /* END Video signal handling section ----------------------------------------------------------------------------------------------------------*/


    if ((vdc.row_counter == vdc.regs[6] + 1) && (vdc.row_counter_y <= vdc.interlaced)) {
        /* the row below the picture */
        next_fetch.at_start[0] = next_fetch.at_start[1] = 1;
        if (vdc.prime_draw || !vdc.draw_active || !vdc.draw_counter_latch) {
            /* with smooth scrolling the rows begin elsewhere. FIXME: not measured when it is fetched then */
            fetch_first_row(!vdc.prime_draw && vdc.draw_active);
        }
    }

    if ((vdc.row_counter == vdc.regs[6] + 1) && (vdc.row_counter_y >> vdc.interlaced) == 1) {
        vdc.draw_active = 0;
        vdc.draw_finished = 1;
    }


    /*  START drawing section ----------------------------------------------------------------------------------------------------------------*/
    /* Handle the beginning of the drawing process/set up, on/after internal row # 0 */
    if (vdc.prime_draw) {
        if ((vdc.row_counter == 0) && (vdc.row_counter_y == (vdc.interlaced & vdc.frame_counter))) {
            /* set up for smooth scroll comparison */
            vdc.draw_counter_y = (vdc.regs[24] & 0x1F);     /* this could be moved up into the screen handling section? */
            vdc.draw_counter = 0;
            vdc.draw_counter_latch = 0;
            bitmap_lines_skipped = vdc.draw_counter_y;
            bitmap_lines_more = 0;
            if (vdc.interlaced) {
                /* The picture moves up by as many lines as set. A bitmap doesn't fit it with odd
                   values: the field that shows the even lines without scrolling skips a line more
                   there, the other one a line less */
                bitmap_lines_skipped = (vdc.draw_counter_y + ((vdc.frame_counter ^ vdc.regs[9]) & 1)) >> 1;
                if ((vdc.draw_counter_y & 1) && (vdc.regs[25] & 0x80)) {
                    bitmap_lines_more = ((vdc.frame_counter ^ vdc.regs[9]) & 1) ? 1 : -1;
                }
                vdc.draw_counter_y += vdc.frame_counter & 1;
                /* the field may have no line left in the row that is scrolled out */
                row_scrolled_out = vdc.draw_counter_y == (vdc.regs[9] & 0x1F) + 1;
            }
        }
        if (row_scrolled_out || !((vdc.row_counter == 0) && (vdc.row_counter_y == (vdc.interlaced & vdc.frame_counter)))) {
            if (row_scrolled_out || vdc.draw_counter_y == (vdc.regs[9] & 0x1F) || (vdc.draw_counter_y + vdc.interlaced) == (vdc.regs[9] & 0x1F)) {
                /* we latch on now and start drawing on the next call, even if that's invisible because it's above the top border */

                /* we are trying to keep the bottom bit the same for the next character row, but only if interlaced */
                vdc.draw_counter_y = ~(vdc.draw_counter_y ^ vdc.regs[9]); /* XNOR */
                vdc.draw_counter_y &= vdc.interlaced;   /* always 0 if non-interlaced, otherwise keep bottom bit of above */
                vdc.draw_counter++;
                vdc.prime_draw = 0;
                vdc.draw_active = 1;
                if (next_fetch.at_start[0]) {
                    take_start_address(0);
                }
                if (next_fetch.at_start[1]) {
                    take_start_address(1);
                }
                if (vdc.regs[25] & 0x80) {
                    next_fetch.address[0] += bitmap_lines_more * (int)(vdc.regs[1] + vdc.skip_after_line);
                    next_fetch.address[0] &= vdc.vdc_address_mask;
                }
                vdc.mem_counter_inc = vdc.screen_text_cols;
                row_begins();
                row_is_new = 1;
                vdc.draw_finished = 0;
            } else {
                vdc.draw_counter_y += 1 + vdc.interlaced;
                vdc.draw_counter_y &= 0x1F;
            }
        }

    /* Handle the normal drawing case */
    } else if (vdc.draw_active) {
        if (vdc.draw_counter_latch) {    /* latch is set if the previous raster line was the last of its character row */
            vdc.draw_counter_y = ~(vdc.draw_counter_y ^ vdc.regs[9]); /* XNOR */
            vdc.draw_counter_y &= vdc.interlaced;   /* always 0 if non-interlaced, otherwise keep bottom bit of above */
            vdc.draw_counter++;
            vdc.draw_counter_latch = 0;

            vdc.mem_counter_inc = vdc.screen_text_cols;
            row_begins();
            row_is_new = 1;
        } else {
            vdc.draw_counter_y += 1 + vdc.interlaced;
            vdc.draw_counter_y &= 0x1F;
        }
        if (vdc.draw_counter_y == (vdc.regs[9] & 0x1F) || (vdc.draw_counter_y + vdc.interlaced) == (vdc.regs[9] & 0x1F)) {
            vdc.draw_counter_latch = 1;
        }
    } else {
        /* FIXME handle the last visible(ish) row situation better
           Implied: vdc.prime_draw == 0 && vdc.draw_active == 0 */
        vdc.draw_counter_latch = 0;
    }
    if (!row_is_new) {
        vdc.row_dark |= height.last_hit;
    }
    height.last_hit = height.hit;
    height.hit = 0;
    vdc_compare_row_end(vdc.regs[9]);
    row_end.this_y = height.next_y;
    if (vdc.draw_counter_y == (vdc.regs[9] & 0x1F) || (vdc.draw_counter_y + vdc.interlaced) == (vdc.regs[9] & 0x1F)) {
        height.next_y = 0;
    } else {
        height.next_y = (vdc.draw_counter_y + 1 + vdc.interlaced) & 0x1F;
    }
    vdc_compare_height();
    row_end.over = row_end.now && vdc.draw_active;
    row_end.now = row_end.hit;
    row_end.hit = 0;

    this_line.active = vdc.draw_active;
    this_line.done = 0;
    this_line.skip_noted = -1;
    this_line.bitmap = !!(vdc.regs[25] & 0x80);
    vdc.bitmap_counter = next_fetch.address[0];
    vdc.raster.ycounter = vdc.draw_counter_y;   /* FIXME quick hack. maybe just use ycounter in the first place? Check side effects with memory inc functions */
    /*  END drawing section ----------------------------------------------------------------------------------------------------------------*/


    /* Decide if the current raster line is visible or not and set draw mode appropriately */
    if (vdc.vsync) {    /* no, we're in vsync */
        /*FIXME change this to always black or some other mode so it works more obviously that you're in vsync vs in the border and make sure it restarts drawing past the pulse */
        vdc.raster.video_mode = VDC_IDLE_MODE;
    } else if ( ((vdc.regs[25] & 0x0F) > ((vdc.regs[22] >> 4) & 0x0F)) ||    /* smooth scroll is > char with */
                ((vdc.regs[25] & 0x10) && ((vdc.regs[25] & 0x0F) == ((vdc.regs[22] >> 4) & 0x0F))) ) { /* or double-pixel/40-column mode and smooth scroll = char width */
        /*FIXME technically this should be black in the foreground area (border remains normal), not just border colour all the way across */
        vdc.raster.video_mode = VDC_IDLE_MODE;
    } else if ( vdc.charwidth < 8 ) {   /* can't do less than 8pixels wide in 80col or 4 pixels wide in 40col mode, both of which this covers */
        vdc.raster.video_mode = VDC_IDLE_MODE;
    } else if (vdc.draw_active && vdc.display_enable) {
        vdc_set_video_mode();   /* show stuff */
    } else {
        vdc.raster.video_mode = VDC_IDLE_MODE;  /* fall through for remaining combinations */
    }


    /* FIXME this is a hack to get the "background" between the "left and right" top & bottom border areas actually drawn when the cache is on.
        Strongly suspect raster code is broken at this point, or at least confused, as it always draws black even though the colours are set.. */
    if (vdc.raster.cache_enabled && !vdc.display_enable) {
        vdc.raster.blank_this_line = 1;
    }

    /* printf("row %03u %02u %03u (%02x %02x) draw %03u %02u raster.cur_line %03u drawactive %02u vsync %01u memcntr %05u bmp_cntr %05u %04x %04x frame %i\n",
        vdc.row_counter, vdc.row_counter_y, vdc.row_counter * ((vdc.regs[9] & 0x1fu)+1) + vdc.row_counter_y, vdc.row_counter, vdc.row_counter_y,
        vdc.draw_counter, vdc.draw_counter_y, vdc.raster.current_line, vdc.draw_active, vdc.vsync, vdc.mem_counter, vdc.bitmap_counter,
        (vdc.attribute_adr + vdc.mem_counter) & vdc.vdc_address_mask, (vdc.screen_adr + vdc.bitmap_counter) & vdc.vdc_address_mask, vdc.frame_counter); */

    vdc_slots_new_line(maincpu_clk - offset, next_line_accu, row_is_new, row_is_new || row_end.over);

    /* actually draw the current raster line */
    draw_line();


    vdc_set_next_alarm(offset);
}


void vdc_calculate_xsync(void)
{
    double vdc_cycles_per_line, host_cycles_per_second;

    host_cycles_per_second = (double)machine_get_cycles_per_second();

    vdc_cycles_per_line = vdc_pixels_per_line()
                          * host_cycles_per_second / VDC_DOT_CLOCK;

    vdc.xsync_increment = (unsigned int)(vdc_cycles_per_line * 65536);
}

void vdc_set_canvas_refresh(int enable)
{
    raster_set_canvas_refresh(&vdc.raster, enable);
}

int vdc_write_snapshot_module(snapshot_t *s)
{
    return vdc_snapshot_write_module(s);
}

int vdc_read_snapshot_module(snapshot_t *s)
{
    return vdc_snapshot_read_module(s);
}

void vdc_screenshot(screenshot_t *screenshot)
{
    raster_screenshot(&vdc.raster, screenshot);
    screenshot->chipid = "VDC";
    screenshot->video_regs = vdc.regs;
    screenshot->screen_ptr = vdc.ram + vdc.screen_adr;
    screenshot->chargen_ptr = vdc.ram + vdc.chargen_adr;
    screenshot->bitmap_ptr = NULL; /* todo */
    screenshot->bitmap_low_ptr = NULL;
    screenshot->bitmap_high_ptr = NULL;
    screenshot->color_ram_ptr = vdc.ram + vdc.attribute_adr;
}

void vdc_async_refresh(struct canvas_refresh_s *refresh)
{
    raster_async_refresh(&vdc.raster, refresh);
}

void vdc_shutdown(void)
{
    raster_shutdown(&vdc.raster);
}
