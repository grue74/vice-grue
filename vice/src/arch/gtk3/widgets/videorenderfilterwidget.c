/** \file   videorenderfilterwidget.c
 * \brief   GTK3 widget to select renderer filter
 *
 * \author  Bas Wassink <b.wassink@ziggo.nl>
 */

/*
 * $VICERES CrtcFilter      xpet xcbm2
 * $VICERES TEDFilter       xplus4
 * $VICERES VDCFilter       x128
 * $VICERES VICFilter       xvic
 * $VICERES VICIIFilter     x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES CrtcCRTShaderCurved     xpet xcbm2
 * $VICERES TEDCRTShaderCurved      xplus4
 * $VICERES VDCCRTShaderCurved      x128
 * $VICERES VICCRTShaderCurved      xvic
 * $VICERES VICIICRTShaderCurved    x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES CrtcCRTShaderCurvature  xpet xcbm2
 * $VICERES TEDCRTShaderCurvature   xplus4
 * $VICERES VDCCRTShaderCurvature   x128
 * $VICERES VICCRTShaderCurvature   xvic
 * $VICERES VICIICRTShaderCurvature x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES CrtcCRTShaderCorner     xpet xcbm2
 * $VICERES TEDCRTShaderCorner      xplus4
 * $VICERES VDCCRTShaderCorner      x128
 * $VICERES VICCRTShaderCorner      xvic
 * $VICERES VICIICRTShaderCorner    x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES CrtcCRTShaderScanlines  xpet xcbm2
 * $VICERES TEDCRTShaderScanlines   xplus4
 * $VICERES VDCCRTShaderScanlines   x128
 * $VICERES VICCRTShaderScanlines   xvic
 * $VICERES VICIICRTShaderScanlines x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES CrtcCRTShaderBeamWidth  xpet xcbm2
 * $VICERES TEDCRTShaderBeamWidth   xplus4
 * $VICERES VDCCRTShaderBeamWidth   x128
 * $VICERES VICCRTShaderBeamWidth   xvic
 * $VICERES VICIICRTShaderBeamWidth x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES CrtcCRTShaderBeamGrow   xpet xcbm2
 * $VICERES TEDCRTShaderBeamGrow    xplus4
 * $VICERES VDCCRTShaderBeamGrow    x128
 * $VICERES VICCRTShaderBeamGrow    xvic
 * $VICERES VICIICRTShaderBeamGrow  x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES CrtcCRTShaderMaskType    xpet xcbm2
 * $VICERES TEDCRTShaderMaskType     xplus4
 * $VICERES VDCCRTShaderMaskType     x128
 * $VICERES VICCRTShaderMaskType     xvic
 * $VICERES VICIICRTShaderMaskType   x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES CrtcCRTShaderMask        xpet xcbm2
 * $VICERES TEDCRTShaderMask         xplus4
 * $VICERES VDCCRTShaderMask         x128
 * $VICERES VICCRTShaderMask         xvic
 * $VICERES VICIICRTShaderMask       x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES CrtcCRTShaderMaskSize    xpet xcbm2
 * $VICERES TEDCRTShaderMaskSize     xplus4
 * $VICERES VDCCRTShaderMaskSize     x128
 * $VICERES VICCRTShaderMaskSize     xvic
 * $VICERES VICIICRTShaderMaskSize   x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES CrtcCRTShaderMaskBend    xpet xcbm2
 * $VICERES TEDCRTShaderMaskBend     xplus4
 * $VICERES VDCCRTShaderMaskBend     x128
 * $VICERES VICCRTShaderMaskBend     xvic
 * $VICERES VICIICRTShaderMaskBend   x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES CrtcCRTShaderEdgeBow     xpet xcbm2
 * $VICERES TEDCRTShaderEdgeBow      xplus4
 * $VICERES VDCCRTShaderEdgeBow      x128
 * $VICERES VICCRTShaderEdgeBow      xvic
 * $VICERES VICIICRTShaderEdgeBow    x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES CrtcCRTShaderCylinder           xpet xcbm2
 * $VICERES TEDCRTShaderCylinder            xplus4
 * $VICERES VDCCRTShaderCylinder            x128
 * $VICERES VICCRTShaderCylinder            xvic
 * $VICERES VICIICRTShaderCylinder          x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES CrtcCRTShaderDamperWires        xpet xcbm2
 * $VICERES TEDCRTShaderDamperWires         xplus4
 * $VICERES VDCCRTShaderDamperWires         x128
 * $VICERES VICCRTShaderDamperWires         xvic
 * $VICERES VICIICRTShaderDamperWires       x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES CrtcCRTShaderDamperStrength      xpet xcbm2
 * $VICERES TEDCRTShaderDamperStrength       xplus4
 * $VICERES VDCCRTShaderDamperStrength       x128
 * $VICERES VICCRTShaderDamperStrength       xvic
 * $VICERES VICIICRTShaderDamperStrength     x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES CrtcCRTShaderBloom       xpet xcbm2
 * $VICERES TEDCRTShaderBloom        xplus4
 * $VICERES VDCCRTShaderBloom        x128
 * $VICERES VICCRTShaderBloom        xvic
 * $VICERES VICIICRTShaderBloom      x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES CrtcCRTShaderHalation    xpet xcbm2
 * $VICERES TEDCRTShaderHalation     xplus4
 * $VICERES VDCCRTShaderHalation     x128
 * $VICERES VICCRTShaderHalation     xvic
 * $VICERES VICIICRTShaderHalation   x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES CrtcCRTShaderVignette    xpet xcbm2
 * $VICERES TEDCRTShaderVignette     xplus4
 * $VICERES VDCCRTShaderVignette     x128
 * $VICERES VICCRTShaderVignette     xvic
 * $VICERES VICIICRTShaderVignette   x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES CrtcCRTShaderAfterglow  xpet xcbm2
 * $VICERES TEDCRTShaderAfterglow   xplus4
 * $VICERES VDCCRTShaderAfterglow   x128
 * $VICERES VICCRTShaderAfterglow   xvic
 * $VICERES VICIICRTShaderAfterglow x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES CrtcCRTShaderConvergence      xpet xcbm2
 * $VICERES TEDCRTShaderConvergence       xplus4
 * $VICERES VDCCRTShaderConvergence       x128
 * $VICERES VICCRTShaderConvergence       xvic
 * $VICERES VICIICRTShaderConvergence     x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES CrtcCRTShaderAfterglowColour  xpet xcbm2
 * $VICERES TEDCRTShaderAfterglowColour   xplus4
 * $VICERES VDCCRTShaderAfterglowColour   x128
 * $VICERES VICCRTShaderAfterglowColour   xvic
 * $VICERES VICIICRTShaderAfterglowColour x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES CrtcCRTShaderMonitor          xpet xcbm2
 * $VICERES TEDCRTShaderMonitor           xplus4
 * $VICERES VDCCRTShaderMonitor           x128
 * $VICERES VICCRTShaderMonitor           xvic
 * $VICERES VICIICRTShaderMonitor         x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES TEDCRTShaderSVideo xplus4
 * $VICERES VICCRTShaderSVideo xvic
 * $VICERES VICIICRTShaderSVideo x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES TEDCRTShaderSVideoBandwidth xplus4
 * $VICERES VICCRTShaderSVideoBandwidth xvic
 * $VICERES VICIICRTShaderSVideoBandwidth x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES TEDCRTShaderSVideoLumaRise xplus4
 * $VICERES VICCRTShaderSVideoLumaRise xvic
 * $VICERES VICIICRTShaderSVideoLumaRise x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES TEDCRTShaderSVideoLumaFall xplus4
 * $VICERES VICCRTShaderSVideoLumaFall xvic
 * $VICERES VICIICRTShaderSVideoLumaFall x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES TEDCRTShaderSVideoStripes xplus4
 * $VICERES VICCRTShaderSVideoStripes xvic
 * $VICERES VICIICRTShaderSVideoStripes x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES TEDCRTShaderSVideoLumaNoise xplus4
 * $VICERES VICCRTShaderSVideoLumaNoise xvic
 * $VICERES VICIICRTShaderSVideoLumaNoise x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES TEDCRTShaderSVideoChromaNoise xplus4
 * $VICERES VICCRTShaderSVideoChromaNoise xvic
 * $VICERES VICIICRTShaderSVideoChromaNoise x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
 * $VICERES TEDCRTShaderSVideoJitter xplus4
 * $VICERES VICCRTShaderSVideoJitter xvic
 * $VICERES VICIICRTShaderSVideoJitter x64 x64sc xscpu64 xdtv64 x128 xcbm5x0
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

#include "vice.h"
#include <gtk/gtk.h>
#include <string.h>

#include "debug_gtk3.h"
#include "resources.h"
#include "vice_gtk3.h"
#include "video.h"

#include "videorenderfilterwidget.h"



/** \brief  List of radio buttons
 */
static const vice_gtk3_radiogroup_entry_t filters[] = {
    { "Unfiltered",     VIDEO_FILTER_NONE },
    { "CRT emulation",  VIDEO_FILTER_CRT },
    { "Scale2x",        VIDEO_FILTER_SCALE2X },
    { "GPU CRT shader", VIDEO_FILTER_GPU },
    { NULL,             -1 }
};


/** \brief  Where the next GPU CRT shader control goes */
typedef struct shader_layout_s {
    GtkWidget *grid;    /**< grid to add to */
    int        row;     /**< next free row */
} shader_layout_t;


/** \brief  Add a label and a control for one GPU CRT shader setting, one row
 *
 * \param[in,out]   lay     layout
 * \param[in]       text    label text
 * \param[in]       tip     tooltip
 * \param[in]       control the control
 */
static void add_shader_row(shader_layout_t *lay, const char *text, const char *tip,
                           GtkWidget *control)
{
    GtkWidget *label = gtk_label_new(text);

    gtk_widget_set_halign(label, GTK_ALIGN_START);
    gtk_widget_set_tooltip_text(label, tip);
    gtk_widget_set_tooltip_text(control, tip);
    /* greyed out together with the control, see set_row_sensitive() */
    g_object_set_data(G_OBJECT(control), "RowLabel", label);

    gtk_grid_attach(GTK_GRID(lay->grid), label, 0, lay->row, 1, 1);
    gtk_grid_attach(GTK_GRID(lay->grid), control, 1, lay->row, 1, 1);
    lay->row++;
}


/** \brief  Grey out or enable a control and its label
 *
 * \param[in]   control     control added with add_shader_row()
 * \param[in]   sensitive   enable
 */
static void set_row_sensitive(GtkWidget *control, gboolean sensitive)
{
    GtkWidget *label = g_object_get_data(G_OBJECT(control), "RowLabel");

    gtk_widget_set_sensitive(control, sensitive);
    if (label != NULL) {
        gtk_widget_set_sensitive(label, sensitive);
    }
}


/** \brief  Add a labelled slider for one GPU CRT shader resource
 *
 * \param[in,out]   lay     layout
 * \param[in]       text    label text
 * \param[in]       tip     tooltip
 * \param[in]       fmt     resource name format, "%s" is the chip
 * \param[in]       chip    video chip prefix
 *
 * \return  the slider
 */
static GtkWidget *add_shader_slider(shader_layout_t *lay, const char *text,
                                    const char *tip, const char *fmt, const char *chip)
{
    GtkWidget *scale;

    scale = vice_gtk3_resource_scale_int_new_sprintf(fmt, GTK_ORIENTATION_HORIZONTAL,
                                                     0, 100, 5, chip);
    gtk_widget_set_hexpand(scale, TRUE);
    gtk_widget_set_size_request(scale, 280, -1);
    add_shader_row(lay, text, tip, scale);
    return scale;
}


/** \brief  Add a labelled slider with its own range
 *
 * \param[in,out]   lay     layout
 * \param[in]       text    label text
 * \param[in]       tip     tooltip
 * \param[in]       fmt     resource name format, "%s" is the chip
 * \param[in]       chip    video chip prefix
 * \param[in]       low     lowest value
 * \param[in]       high    highest value
 * \param[in]       step    step
 *
 * \return  the slider
 */
static GtkWidget *add_shader_slider_range(shader_layout_t *lay, const char *text,
                                          const char *tip, const char *fmt, const char *chip,
                                          int low, int high, int step)
{
    GtkWidget *scale;

    scale = vice_gtk3_resource_scale_int_new_sprintf(fmt, GTK_ORIENTATION_HORIZONTAL,
                                                     low, high, step, chip);
    gtk_widget_set_hexpand(scale, TRUE);
    gtk_widget_set_size_request(scale, 280, -1);
    add_shader_row(lay, text, tip, scale);
    return scale;
}


/** \brief  Phosphor mask types */
static const vice_gtk3_combo_entry_int_t mask_types[] = {
    { "Off",                       0 },
    { "Aperture grille (stripes)", 1 },
    { "Slot mask",                 2 },
    { "Dot mask",                  3 },
    VICE_GTK3_COMBO_ENTRY_INT_LIST_END
};


/** \brief  Phosphor mask sizes */
static const vice_gtk3_combo_entry_int_t mask_sizes[] = {
    { "Auto",     0 },
    { "1 pixel (dot mask)", 1 },
    { "2 pixels", 2 },
    { "3 pixels", 3 },
    { "4 pixels", 4 },
    { "6 pixels", 6 },
    VICE_GTK3_COMBO_ENTRY_INT_LIST_END
};


/** \brief  Shapes of the curved screen */
static const vice_gtk3_combo_entry_int_t screen_shapes[] = {
    { "Curved both ways",                    0 },
    { "Curved sideways only (Trinitron)",    1 },
    VICE_GTK3_COMBO_ENTRY_INT_LIST_END
};


/** \brief  Damper wires of an aperture grille */
static const vice_gtk3_combo_entry_int_t damper_wires[] = {
    { "None",                       0 },
    { "One (small tubes)",          1 },
    { "Two (larger tubes)",         2 },
    VICE_GTK3_COMBO_ENTRY_INT_LIST_END
};


/** \brief  Phosphor mask bent with the curvature */
static const vice_gtk3_combo_entry_int_t mask_bends[] = {
    { "Straight",                 0 },
    { "Bent with the tube, soft",  2 },
    { "Bent with the tube, crisp", 1 },
    VICE_GTK3_COMBO_ENTRY_INT_LIST_END
};


/** \brief  Add a labelled combo box for one GPU CRT shader resource
 *
 * \param[in,out]   lay     layout
 * \param[in]       text    label text
 * \param[in]       tip     tooltip
 * \param[in]       fmt     resource name format, "%s" is the chip
 * \param[in]       entries combo box entries
 * \param[in]       chip    video chip prefix
 *
 * \return  the combo box
 */
static GtkWidget *add_shader_combo(shader_layout_t *lay, const char *text,
                                   const char *tip, const char *fmt,
                                   const vice_gtk3_combo_entry_int_t *entries,
                                   const char *chip)
{
    GtkWidget *combo;

    combo = vice_gtk3_resource_combo_int_new_sprintf(fmt, entries, chip);
    gtk_widget_set_halign(combo, GTK_ALIGN_START);
    add_shader_row(lay, text, tip, combo);
    return combo;
}


/** \brief  Monitor types */
static const vice_gtk3_combo_entry_int_t monitor_types[] = {
    { "Colour",                        0 },
    { "Black & white (P4 phosphor)",   1 },
    { "Green (P1 phosphor)",           2 },
    { "Amber (P3 phosphor)",           3 },
    VICE_GTK3_COMBO_ENTRY_INT_LIST_END
};


/** \brief  Phosphor afterglow (ms) set when the monitor type is chosen
 *
 * White phosphor fades fast, green slower, amber slowest; the afterglow
 * slider can still be changed afterwards.
 */
static const int monitor_afterglow[] = { 15, 15, 40, 60 };


/** \brief  Grey out the controls that don't apply now
 *
 * A monochrome monitor has no phosphor mask, one beam (no misconvergence)
 * and one phosphor (no afterglow colour); the mask settings also only matter
 * while the mask is on.
 *
 * \param[in]   grid    controls grid from video_crt_shader_controls_create()
 */
static void update_sensitivity(GtkWidget *grid)
{
    GtkWidget *monitor = g_object_get_data(G_OBJECT(grid), "MonitorCombo");
    GtkWidget *mask_type = g_object_get_data(G_OBJECT(grid), "MaskTypeCombo");
    GtkWidget *damper = g_object_get_data(G_OBJECT(grid), "DamperCombo");
    GPtrArray *mask_controls = g_object_get_data(G_OBJECT(grid), "MaskControls");
    GPtrArray *colour_controls = g_object_get_data(G_OBJECT(grid), "ColourControls");
    GtkWidget *damper_strength = g_object_get_data(G_OBJECT(grid), "DamperStrength");
    gboolean colour;
    gboolean mask_on;
    gboolean grille;
    guint i;

    if (monitor == NULL || mask_type == NULL || mask_controls == NULL || colour_controls == NULL) {
        return;     /* still being built */
    }
    colour = gtk_combo_box_get_active(GTK_COMBO_BOX(monitor)) <= 0;
    mask_on = gtk_combo_box_get_active(GTK_COMBO_BOX(mask_type)) > 0;

    set_row_sensitive(mask_type, colour);
    for (i = 0; i < mask_controls->len; i++) {
        set_row_sensitive(g_ptr_array_index(mask_controls, i), colour && mask_on);
    }
    /* only an aperture grille has damper wires */
    grille = colour && gtk_combo_box_get_active(GTK_COMBO_BOX(mask_type)) == 1;
    set_row_sensitive(damper, grille);
    set_row_sensitive(damper_strength, grille && gtk_combo_box_get_active(GTK_COMBO_BOX(damper)) > 0);
    for (i = 0; i < colour_controls->len; i++) {
        set_row_sensitive(g_ptr_array_index(colour_controls, i), colour);
    }
}


/** \brief  Handler for the 'changed' event of the mask type and damper wires combo boxes
 *
 * \param[in]   combo   combo box
 * \param[in]   grid    controls grid
 */
static void on_mask_type_changed(GtkWidget *combo, gpointer grid)
{
    update_sensitivity(GTK_WIDGET(grid));
}


/** \brief  Handler for the 'changed' event of the monitor type combo box
 *
 * Sets the afterglow typical of the chosen phosphor.
 *
 * \param[in]   combo   combo box
 * \param[in]   grid    controls grid
 */
static void on_monitor_changed(GtkWidget *combo, gpointer grid)
{
    GtkWidget *afterglow = g_object_get_data(G_OBJECT(grid), "AfterglowScale");
    int type = gtk_combo_box_get_active(GTK_COMBO_BOX(combo));

    if (afterglow != NULL && type >= 0 && type < (int)G_N_ELEMENTS(monitor_afterglow)) {
        vice_gtk3_resource_scale_int_set(afterglow, monitor_afterglow[type]);
    }
    update_sensitivity(GTK_WIDGET(grid));
}


/** \brief  Handler for the 'toggled' event of the "Curved screen" check button
 *
 * The curvature strength only matters while the screen is curved.
 *
 * \param[in]   check   check button
 * \param[in]   scale   curvature slider
 */
static void on_curved_toggled(GtkWidget *check, gpointer scale)
{
    set_row_sensitive(GTK_WIDGET(scale),
                      gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(check)));
}


/** \brief  Handler for the 'toggled' event of the "S-Video signal" check button
 *
 * The S-Video settings only matter while it is on, and VICE's CRT emulation
 * underneath only while it is off.
 *
 * \param[in]   check   check button
 * \param[in]   palemu  "VICE's CRT emulation underneath" check button
 */
static void on_svideo_toggled(GtkWidget *check, gpointer palemu)
{
    GPtrArray *controls = g_object_get_data(G_OBJECT(check), "SVideoControls");
    gboolean on = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(check));
    guint i;

    gtk_widget_set_sensitive(GTK_WIDGET(palemu), !on);
    for (i = 0; i < controls->len; i++) {
        set_row_sensitive(g_ptr_array_index(controls, i), on);
    }
}


/** \brief  Add the S-Video signal controls (chips with a PAL/NTSC output)
 *
 * \param[in,out]   lay     layout
 * \param[in]       chip    video chip prefix
 * \param[in]       palemu  "VICE's CRT emulation underneath" check button
 * \param[in,out]   row     box with \a palemu, "S-Video signal" goes next to it
 */
static void add_svideo_controls(shader_layout_t *lay, const char *chip, GtkWidget *palemu,
                                GtkWidget *row)
{
    GPtrArray *controls = g_ptr_array_new();
    GtkWidget *check;

    check = vice_gtk3_resource_check_button_new_sprintf("%sCRTShaderSVideo",
                                                        "S-Video signal (experimental)", chip);
    gtk_widget_set_tooltip_text(check,
            "Experimental: the PAL decoding is not right yet. "
            "The picture as a monitor shows it from the S-Video (luma + chroma) "
            "output, like the S-Video shader of the Denise emulator. Used instead of "
            "VICE's CRT emulation underneath. The colour settings, odd line phase and "
            "offset (Hanover bars) and the delay line type of the CRT page apply; blur "
            "does not, the bandwidth below takes its place.");
    gtk_box_pack_start(GTK_BOX(row), check, FALSE, FALSE, 0);

    g_ptr_array_add(controls, add_shader_slider_range(lay, "Filter length",
            "Length of the luma and chroma bandwidth filters. Longer = softer picture "
            "and wider colour bleeding, 1 = no filter.",
            "%sCRTShaderSVideoBandwidth", chip, 1, 21, 2));
    g_ptr_array_add(controls, add_shader_slider_range(lay, "Luma rise (1/10 pixel)",
            "How long the brightness takes to go up. Thin bright details on a dark "
            "background get darker. 10 = at once.",
            "%sCRTShaderSVideoLumaRise", chip, 10, 40, 1));
    g_ptr_array_add(controls, add_shader_slider_range(lay, "Luma fall (1/10 pixel)",
            "How long the brightness takes to go down. Bright details leave a short "
            "shade to their right. 10 = at once.",
            "%sCRTShaderSVideoLumaFall", chip, 10, 40, 1));
    if (strcmp(chip, "VICII") == 0) {
        g_ptr_array_add(controls, add_shader_slider_range(lay, "VIC-II stripes",
                "The VIC-II's clock lines leak into the luma as faint vertical stripes, "
                "repeating every 8 pixels. 0 = none.",
                "%sCRTShaderSVideoStripes", chip, 0, 250, 5));
    }
    g_ptr_array_add(controls, add_shader_slider(lay, "Luma noise (%)",
            "Random brightness noise. 0 = none.",
            "%sCRTShaderSVideoLumaNoise", chip));
    g_ptr_array_add(controls, add_shader_slider(lay, "Chroma noise (%)",
            "Random colour noise. 0 = none.",
            "%sCRTShaderSVideoChromaNoise", chip));
    g_ptr_array_add(controls, add_shader_slider(lay, "Line jitter",
            "Every line is shifted sideways by a random amount, new in each frame. "
            "0 = none, 100 = up to 1 % of the picture width.",
            "%sCRTShaderSVideoJitter", chip));

    g_object_set_data_full(G_OBJECT(check), "SVideoControls", controls,
                           (GDestroyNotify)g_ptr_array_unref);
    g_signal_connect(check, "toggled", G_CALLBACK(on_svideo_toggled), palemu);
    on_svideo_toggled(check, palemu);
}


/** \brief  Add all GPU CRT shader controls
 *
 * \param[in,out]   lay     layout
 * \param[in]       chip    video chip prefix
 */
static void add_shader_controls(shader_layout_t *lay, const char *chip)
{
    GtkWidget *curved;
    GtkWidget *curvature;
    GtkWidget *edge_bow;
    GtkWidget *shape;
    GtkWidget *damper;
    GtkWidget *monitor;
    GtkWidget *mask_type;
    GtkWidget *afterglow;
    GPtrArray *mask_controls;
    GPtrArray *colour_controls;

    monitor = add_shader_combo(lay, "Monitor type",
            "Colour, or a monochrome monitor: it shows only the brightness (luma) of "
            "the picture, in the colour of its phosphor, without a phosphor mask. "
            "Choosing a type also sets the phosphor afterglow typical of it (white "
            "15 ms, green 40 ms, amber 60 ms).",
            "%sCRTShaderMonitor", monitor_types, chip);

    /* VICE's own CRT emulation under the shader (every chip has some) */
    {
        GtkWidget *palemu = vice_gtk3_resource_check_button_new_sprintf("%sCRTShaderPALEmulation",
                "VICE's CRT emulation underneath", chip);
        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
        int pal = strcmp(chip, "VICII") == 0 || strcmp(chip, "VIC") == 0 || strcmp(chip, "TED") == 0;

        gtk_widget_set_tooltip_text(palemu, pal
                ? "VICE's own CRT emulation runs first and the shader works on its "
                  "picture: PAL/NTSC colour blending (delay line, also the 1084 style "
                  "U only one), odd line phase and offset, blur and the colour settings "
                  "of the CRT page. Its scanline shade is left out (the shader draws the "
                  "scanlines). Untick for the plain palette colours: sharper, without "
                  "the colour blending."
                : "VICE's own CRT emulation runs first and the shader works on its "
                  "picture: blur and the colour settings of the CRT page. Its scanline "
                  "shade is left out (the shader draws the scanlines). Untick for the "
                  "plain palette colours.");
        gtk_box_pack_start(GTK_BOX(row), palemu, FALSE, FALSE, 0);
        gtk_grid_attach(GTK_GRID(lay->grid), row, 0, lay->row, 2, 1);
        lay->row++;
        if (pal) {
            add_svideo_controls(lay, chip, palemu, row);
        }
    }

    curved = vice_gtk3_resource_check_button_new_sprintf("%sCRTShaderCurved",
                                                         "Curved screen",
                                                         chip);
    gtk_widget_set_tooltip_text(curved,
            "Bulge the picture like a CRT tube. Untick for a flat screen; "
            "the curvature strength below is kept for when you turn it back on.");
    gtk_grid_attach(GTK_GRID(lay->grid), curved, 0, lay->row, 2, 1);
    lay->row++;

    curvature = add_shader_slider(lay, "Screen curvature (%)",
                                  "How much the picture bulges like a CRT tube. 0 = flat.",
                                  "%sCRTShaderCurvature", chip);
    g_signal_connect(curved, "toggled", G_CALLBACK(on_curved_toggled), curvature);
    on_curved_toggled(curved, curvature);

    shape = add_shader_combo(lay, "Screen shape",
            "Most tubes curve both ways. Sony's Trinitron tubes (PVM, BVM, many TVs and "
            "monitors) are part of a cylinder: curved from side to side, straight from "
            "top to bottom.",
            "%sCRTShaderCylinder", screen_shapes, chip);
    g_signal_connect(curved, "toggled", G_CALLBACK(on_curved_toggled), shape);
    on_curved_toggled(curved, shape);

    edge_bow = add_shader_slider(lay, "Edge bow (%)",
                                 "Bends the edge of the picture further than the picture itself: "
                                 "on many tubes the lit area's sides bow more than the picture "
                                 "does. The middle of each side stays put, the corners pull in "
                                 "and trim a little of the picture. 0 = the edge follows the "
                                 "picture's curvature.",
                                 "%sCRTShaderEdgeBow", chip);
    g_signal_connect(curved, "toggled", G_CALLBACK(on_curved_toggled), edge_bow);
    on_curved_toggled(curved, edge_bow);

    add_shader_slider(lay, "Rounded corners (%)",
                      "Size of the rounded picture corners. 0 = square.",
                      "%sCRTShaderCorner", chip);
    add_shader_slider(lay, "Scanlines (%)",
                      "Darkness of the gaps between the lines. The lines are drawn as beams: "
                      "bright lines are wider than dark ones. 0 = no scanlines.",
                      "%sCRTShaderScanlines", chip);
    add_shader_slider(lay, "Line thickness (%)",
                      "Height of the scanline beam. Low = thin sharp lines with wide dark gaps "
                      "(like a sharp monitor), high = thick soft lines (like a TV).",
                      "%sCRTShaderBeamWidth", chip);
    add_shader_slider(lay, "Bright line widening (%)",
                      "How much brighter lines grow taller than dark ones, so bright areas "
                      "close the gaps like on a real tube. 0 = all lines the same height.",
                      "%sCRTShaderBeamGrow", chip);

    mask_type = add_shader_combo(lay, "Phosphor mask",
            "The pattern of red, green and blue phosphors on the tube, drawn in screen "
            "pixels. Aperture grille = stripes (Trinitron), slot mask = stripes with "
            "breaks (most TVs, Commodore 1084), dot mask = staggered dots.",
            "%sCRTShaderMaskType", mask_types, chip);

    /* mask settings, greyed while the mask is off */
    mask_controls = g_ptr_array_new();
    g_ptr_array_add(mask_controls, add_shader_combo(lay, "Mask size",
            "Screen pixels per red-green-blue group. Auto picks 2 below 1100 pixels "
            "picture height, 3 below 1800 and 4 above (4K). 1 pixel is for the dot mask: the "
            "smallest dots a screen can show, best with the straight mask shape (the other "
            "masks use 2 pixels then). The size of 6 suits screens "
            "whose own subpixels clash with thin stripes (QD-OLED).",
            "%sCRTShaderMaskSize", mask_sizes, chip));
    g_ptr_array_add(mask_controls, add_shader_combo(lay, "Mask shape",
            "On a real tube the phosphors are on the curved glass, so the mask bends "
            "with the picture. Bent draws it that way: stripes are spread over the "
            "screen's red, green and blue subpixels (made for screens with R, G, B "
            "subpixels from left to right), and the gaps of the slot and dot masks "
            "over pixel rows. Crisp is sharpest, with a faint ripple near the sides; "
            "soft is even everywhere but a little softer. The gaps of the slot and dot "
            "masks lose some definition near the corners.",
            "%sCRTShaderMaskBend", mask_bends, chip));
    g_ptr_array_add(mask_controls, add_shader_slider(lay, "Mask strength (%)",
            "How dark the gaps between the phosphors are. The picture is brightened to "
            "keep the same average brightness.",
            "%sCRTShaderMask", chip));
    g_ptr_array_add(mask_controls, add_shader_slider(lay, "Bloom (%)",
            "Bright colours need more light than a masked pixel can give. Bloom spreads "
            "that light over the gaps, so highlights stay bright and the mask fades in "
            "them, as on a real tube. 0 = the mask darkens highlights.",
            "%sCRTShaderBloom", chip));
    damper = add_shader_combo(lay, "Damper wires",
            "The aperture grille's stripes are held still by one or two very thin "
            "horizontal wires, seen as faint dark lines on a bright picture: one about "
            "two thirds down on small tubes, two on larger ones. None hides them.",
            "%sCRTShaderDamperWires", damper_wires, chip);
    g_object_set_data(G_OBJECT(lay->grid), "DamperCombo", damper);
    g_object_set_data(G_OBJECT(lay->grid), "DamperStrength",
            add_shader_slider(lay, "Damper wire strength (%)",
            "How dark the damper wires are. 0 = invisible, 25 = faint, 100 = darkest.",
            "%sCRTShaderDamperStrength", chip));
    g_signal_connect(damper, "changed", G_CALLBACK(on_mask_type_changed), lay->grid);
    g_object_set_data_full(G_OBJECT(lay->grid), "MaskControls", mask_controls,
                           (GDestroyNotify)g_ptr_array_unref);
    g_signal_connect(mask_type, "changed", G_CALLBACK(on_mask_type_changed), lay->grid);

    add_shader_slider(lay, "Halation (%)",
            "A wide soft glow around bright areas, from light scattered in the thick "
            "tube glass. It also softens the scanlines and the mask: above about 30 % "
            "they start to wash out. 0 = none.",
            "%sCRTShaderHalation", chip);
    add_shader_slider(lay, "Vignette (%)",
            "Darker edges and corners, like the brightness falloff of a tube. 0 = none.",
            "%sCRTShaderVignette", chip);
    /* colour monitor only, greyed for a monochrome one */
    colour_controls = g_ptr_array_new();
    g_ptr_array_add(colour_controls, add_shader_slider(lay, "Convergence error (%)",
            "The red and blue beams land a little beside the green one, more towards "
            "the edges, giving thin colour fringes on sharp edges. 100 = one C64 pixel "
            "at the corners. 0 = perfect convergence.",
            "%sCRTShaderConvergence", chip));
    afterglow = add_shader_slider(lay, "Phosphor afterglow (ms)",
            "How long the phosphor keeps glowing after a frame, so moving "
            "objects leave a short fading trail. 0 = none, 10-30 = typical TV.",
            "%sCRTShaderAfterglow", chip);
    g_ptr_array_add(colour_controls, add_shader_slider(lay, "Afterglow colour (%)",
            "Real phosphors fade at different speeds: blue first, red last, so moving "
            "bright objects leave a warm trail. 100 = green and blue fade in 65 % and "
            "30 % of the time. 0 = all colours fade alike.",
            "%sCRTShaderAfterglowColour", chip));
    g_object_set_data_full(G_OBJECT(lay->grid), "ColourControls", colour_controls,
                           (GDestroyNotify)g_ptr_array_unref);

    g_object_set_data(G_OBJECT(lay->grid), "MonitorCombo", monitor);
    g_object_set_data(G_OBJECT(lay->grid), "MaskTypeCombo", mask_type);
    g_object_set_data(G_OBJECT(lay->grid), "AfterglowScale", afterglow);
    g_signal_connect(monitor, "changed", G_CALLBACK(on_monitor_changed), lay->grid);
    update_sensitivity(lay->grid);
}


/** \brief  Create the GPU CRT shader controls, one row per setting
 *
 * Used by the GPU CRT shader settings page and the shader controls window.
 *
 * \param[in]   chip    video chip prefix
 *
 * \return  GtkGrid
 */
GtkWidget *video_crt_shader_controls_create(const char *chip)
{
    shader_layout_t lay;

    lay.grid = gtk_grid_new();
    lay.row = 0;
    gtk_grid_set_row_spacing(GTK_GRID(lay.grid), 4);
    gtk_grid_set_column_spacing(GTK_GRID(lay.grid), 16);
    add_shader_controls(&lay, chip);
    gtk_widget_show_all(lay.grid);
    return lay.grid;
}


/** \brief  Create widget to control render filter resources
 *
 * \param[in]   chip    video chip prefix
 *
 * \return  GtkGrid
 */
GtkWidget *video_render_filter_widget_create(const char *chip)
{
    GtkWidget *grid;
    GtkWidget *label;
    GtkWidget *render;
    GtkWidget *note;

    grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);

    label = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(label), "<b>Render filter</b>");
    gtk_widget_set_halign(label, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(grid), label, 0, 0, 1, 1);

    render = vice_gtk3_resource_radiogroup_new_sprintf("%sFilter",
                                                       filters,
                                                       GTK_ORIENTATION_VERTICAL,
                                                       chip);
    gtk_grid_attach(GTK_GRID(grid), render, 0, 1, 1, 1);
    gtk_widget_set_tooltip_text(render,
            "GPU CRT shader: VICE's PAL/NTSC colour emulation, with screen curvature, "
            "scanlines and phosphor afterglow drawn by the GPU (DirectX and OpenGL 3+).");

    note = gtk_label_new("GPU CRT shader settings: the \"GPU CRT shader\" page,\n"
                         "or Settings \u2192 GPU CRT shader controls...");
    gtk_widget_set_halign(note, GTK_ALIGN_START);
    gtk_widget_set_margin_start(note, 16);
    gtk_widget_set_sensitive(note, FALSE);
    gtk_grid_attach(GTK_GRID(grid), note, 0, 2, 1, 1);

    gtk_widget_show_all(grid);
    return grid;
}


/** \brief  Set callback function to trigger on radio button toggles
 *
 * \param[in,out]   widget      render filter widget
 * \param[in]       callback    function accepting the radio button and its value
 */
void video_render_filter_widget_add_callback(GtkWidget *widget,
                                             void (*callback)(GtkWidget *, int))
{
    GtkWidget *group;

    group = gtk_grid_get_child_at(GTK_GRID(widget), 0, 1);
    vice_gtk3_resource_radiogroup_add_callback(group, callback);
}
