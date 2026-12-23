/*
 * render1x1svideo.h - 1x1 and 2x1 S-Video (separate luma/chroma) signal renderer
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

#ifndef VICE_RENDER1X1SVIDEO_H
#define VICE_RENDER1X1SVIDEO_H

#include "types.h"

#include "video.h"

void render_32_1x1_svideo(video_render_color_tables_t *color_tab,
                          const uint8_t *src, uint8_t *trg,
                          int width, int height,
                          int xs, int ys, int xt, int yt,
                          int pitchs, int pitcht,
                          int pal, int scale, video_render_config_t *config);
#endif
