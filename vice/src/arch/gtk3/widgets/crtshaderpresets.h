/** \file   crtshaderpresets.h
 * \brief   Named looks for the GPU CRT shader (1084, PVM, ...) - header
 *
 * \author  Jarkko Lehti
 */

/*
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

#ifndef VICE_CRTSHADERPRESETS_H
#define VICE_CRTSHADERPRESETS_H

#include <gtk/gtk.h>

GtkWidget *crt_shader_presets_create(const char *chip, void (*applied)(GtkWidget *),
                                     GtkWidget *panel);
void crt_shader_presets_sync(GtkWidget *presets);
void crt_shader_presets_refresh(GtkWidget *presets);
char *crt_shader_presets_current(const char *chip);
void crt_shader_presets_reset(const char *chip);

#endif
