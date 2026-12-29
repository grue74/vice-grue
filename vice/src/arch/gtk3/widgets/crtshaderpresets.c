/** \file   crtshaderpresets.c
 * \brief   Named looks for the GPU CRT shader (1084, PVM, ...)
 *
 * A list with built-in presets and the user's own saved ones. A preset holds
 * the shader settings only, not the CRT page's colours. The user's presets
 * are in crtshader-presets.txt in the user config directory, one per line:
 * the name, a tab and "Setting=value;Setting=value;...".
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

#include "vice.h"
#include <gtk/gtk.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "archdep.h"
#include "lib.h"
#include "log.h"
#include "resources.h"
#include "util.h"
#include "video.h"

#include "crtshaderpresets.h"


/** \brief  The shader's resources, without the chip and "CRTShader" */
static const char * const shader_resources[] = {
    "Monitor",
    "Curved",
    "Curvature",
    "Cylinder",
    "Corner",
    "EdgeBow",
    "Scanlines",
    "BeamWidth",
    "BeamGrow",
    "MaskType",
    "Mask",
    "MaskSize",
    "MaskBend",
    "DamperWires",
    "DamperStrength",
    "Bloom",
    "Halation",
    "Vignette",
    "Convergence",
    "Afterglow",
    "AfterglowColour",
    "PALEmulation",
    "SVideo",
    "SVideoBandwidth",
    "SVideoLumaRise",
    "SVideoLumaFall",
    "SVideoStripes",
    "SVideoLumaNoise",
    "SVideoChromaNoise",
    "SVideoJitter",
};

#define NUM_RESOURCES ((int)G_N_ELEMENTS(shader_resources))


/** \brief  A preset: settings it doesn't name get their defaults */
typedef struct preset_s {
    const char *name;
    const char *values;
} preset_t;


/** \brief  Built-in presets
 *
 * The masks follow the tubes: the 1084 has a slot mask with 0.42 mm pitch
 * (about 640 triads across), as has the Philips CM8833 and CM8833-II (tube
 * M34EAQ10X in both, service manuals), the Sony monitors an aperture grille. Mask size
 * 3 gives 960 triads across a full height 4:3 picture on a 4K screen (about
 * 720 TV lines), size 2 gives 1440. The Panasonic BT-H1450Y has a 14" shadow
 * mask tube (M34JEF037X/E) with 0.31 mm dot pitch and 750 TV lines (service
 * manual): about 3.4 pixels on that screen, so size 3. The other values are
 * chosen by eye.
 *
 * None of them uses the S-Video signal emulation (CRTShaderSVideo): its PAL
 * decoding is wrong. They have VICE's own PAL emulation underneath.
 */
static const preset_t builtin_presets[] = {
    { "Default", "" },
    { "Commodore 1084",
      "MaskType=2;Mask=55;MaskBend=2;Curvature=25;EdgeBow=10;Corner=30;"
      "Scanlines=65;BeamWidth=40;BeamGrow=80;Halation=8;Vignette=10;"
      "Convergence=15;Afterglow=15;AfterglowColour=50" },
    { "Philips CM8833",
      "MaskType=2;Mask=55;MaskBend=2;Curvature=22;EdgeBow=10;Corner=25;"
      "Scanlines=65;BeamWidth=38;BeamGrow=80;Halation=8;Vignette=10;"
      "Convergence=15;Afterglow=15;AfterglowColour=50" },
    { "Sony PVM",
      "MaskType=1;Mask=60;MaskSize=3;Bloom=80;Curvature=10;Cylinder=1;Corner=10;"
      "DamperWires=1;Scanlines=85;BeamWidth=25;BeamGrow=65;Halation=4;"
      "Afterglow=12;AfterglowColour=50" },
    { "Sony BVM",
      "MaskType=1;Mask=50;MaskSize=2;Bloom=80;Curvature=6;Cylinder=1;Corner=6;"
      "DamperWires=2;Scanlines=95;BeamWidth=12;BeamGrow=60;Halation=2;"
      "Afterglow=12;AfterglowColour=50" },
    { "Panasonic BT-H1450Y",
      "MaskType=3;Mask=55;MaskSize=3;MaskBend=2;Bloom=80;Curvature=18;EdgeBow=6;"
      "Corner=15;Scanlines=80;BeamWidth=28;BeamGrow=65;Halation=5;Vignette=5;"
      "Convergence=10;Afterglow=12;AfterglowColour=50" },
    { "Trinitron TV",
      "MaskType=1;Mask=60;Curvature=25;Cylinder=1;Corner=20;DamperWires=2;"
      "Scanlines=55;BeamWidth=50;BeamGrow=80;Halation=10;Vignette=12;"
      "Convergence=20;Afterglow=15;AfterglowColour=60" },
    { "Old colour TV",
      "MaskType=2;Mask=60;MaskBend=2;Curvature=35;EdgeBow=20;Corner=70;"
      "Scanlines=40;BeamWidth=60;BeamGrow=90;Halation=20;Vignette=25;"
      "Convergence=40;Afterglow=20;AfterglowColour=80" },
    { "Green monitor",
      "Monitor=2;Curvature=20;Corner=30;Scanlines=65;BeamWidth=35;BeamGrow=70;"
      "Halation=8;Vignette=10;Afterglow=40" },
    { "Amber monitor",
      "Monitor=3;Curvature=20;Corner=30;Scanlines=65;BeamWidth=35;BeamGrow=70;"
      "Halation=8;Vignette=10;Afterglow=60" },
    { "Black & white TV",
      "Monitor=1;Curvature=35;EdgeBow=20;Corner=70;Scanlines=45;BeamWidth=55;"
      "BeamGrow=90;Halation=18;Vignette=25;Afterglow=15" },
};

#define NUM_BUILTIN ((int)G_N_ELEMENTS(builtin_presets))


/** \brief  Own settings of each chip from before a preset was chosen
 *
 * Kept until VICE exits, also when the window with the list is closed.
 */
static GHashTable *own_settings = NULL;


/** \brief  State of one preset list */
typedef struct state_s {
    char *chip;                     /**< video chip prefix */
    void (*applied)(GtkWidget *);   /**< called after a preset was applied */
    GtkWidget *panel;               /**< its argument */
    GtkWidget *combo;
    GtkWidget *delete_button;
    GtkWidget *popover;             /**< "Save as..." */
    GtkWidget *entry;
    GtkWidget *message;
    gulong handler;                 /**< combo's "changed" handler */
    char *listed;                   /**< the user's presets in the list, see user_text() */
} state_t;


/** \brief  Does a setting do something for this chip?
 *
 * The S-Video signal exists only for chips with a PAL/NTSC output, the
 * stripes only for the VIC-II.
 */
static gboolean resource_used(const char *chip, const char *setting)
{
    if (strcmp(setting, "SVideoStripes") == 0) {
        return strcmp(chip, "VICII") == 0;
    }
    if (strncmp(setting, "SVideo", 6) == 0) {
        return strcmp(chip, "VICII") == 0 || strcmp(chip, "VIC") == 0 || strcmp(chip, "TED") == 0;
    }
    return TRUE;
}


/** \brief  Value a preset gives a setting
 *
 * \param[in]   chip    video chip prefix
 * \param[in]   values  "Setting=value;..."
 * \param[in]   setting name in shader_resources[]
 * \param[out]  value   value
 *
 * \return  FALSE if the chip doesn't have or use the setting
 */
static gboolean preset_value(const char *chip, const char *values, const char *setting, int *value)
{
    size_t len = strlen(setting);
    const char *p = values;
    char name[64];

    snprintf(name, sizeof name, "%sCRTShader%s", chip, setting);
    if (!resource_used(chip, setting) || !resources_exists(name)) {
        return FALSE;
    }
    while (p != NULL) {
        if (strncmp(p, setting, len) == 0 && p[len] == '=') {
            *value = atoi(p + len + 1);
            return TRUE;
        }
        p = strchr(p, ';');
        if (p != NULL) {
            p++;
        }
    }
    return resources_get_default_value(name, value) == 0;
}


/** \brief  Do the current settings equal a preset? */
static gboolean preset_matches(const char *chip, const char *values)
{
    int i;

    for (i = 0; i < NUM_RESOURCES; i++) {
        int wanted;
        int current;

        if (preset_value(chip, values, shader_resources[i], &wanted)
                && resources_get_int_sprintf("%sCRTShader%s", &current, chip, shader_resources[i]) == 0
                && current != wanted) {
            return FALSE;
        }
    }
    return TRUE;
}


/** \brief  Set the shader settings of a preset */
static void preset_apply(const char *chip, const char *values)
{
    int i;

    for (i = 0; i < NUM_RESOURCES; i++) {
        int wanted;
        int current;

        if (preset_value(chip, values, shader_resources[i], &wanted)
                && resources_get_int_sprintf("%sCRTShader%s", &current, chip, shader_resources[i]) == 0
                && current != wanted) {
            resources_set_int_sprintf("%sCRTShader%s", wanted, chip, shader_resources[i]);
        }
    }
}


/** \brief  The current settings as preset values (g_free() it) */
static char *current_values(const char *chip)
{
    GString *str = g_string_new(NULL);
    int i;

    for (i = 0; i < NUM_RESOURCES; i++) {
        int value;

        if (preset_value(chip, "", shader_resources[i], &value)
                && resources_get_int_sprintf("%sCRTShader%s", &value, chip, shader_resources[i]) == 0) {
            g_string_append_printf(str, "%s%s=%d", str->len > 0 ? ";" : "", shader_resources[i], value);
        }
    }
    return g_string_free(str, FALSE);
}


/** \brief  Set all shader settings of a chip to their defaults
 *
 * \param[in]   chip    video chip prefix
 */
void crt_shader_presets_reset(const char *chip)
{
    preset_apply(chip, "");
}


/* ---- the user's presets -------------------------------------------------- */

/** \brief  Path of the preset file (lib_free() it) */
static char *user_path(void)
{
    return util_join_paths(archdep_user_config_path(), "crtshader-presets.txt", NULL);
}


/** \brief  Read the user's presets
 *
 * \return  lines "name<tab>values" (g_ptr_array_unref() it)
 */
static GPtrArray *user_read(void)
{
    GPtrArray *list = g_ptr_array_new_with_free_func(g_free);
    char *path = user_path();
    gchar *text = NULL;

    if (g_file_get_contents(path, &text, NULL, NULL)) {
        gchar **lines = g_strsplit(text, "\n", -1);
        int i;

        for (i = 0; lines[i] != NULL; i++) {
            char *tab = strchr(g_strchomp(lines[i]), '\t');

            if (tab != NULL && tab != lines[i] && g_utf8_validate(lines[i], -1, NULL)) {
                g_ptr_array_add(list, g_strdup(lines[i]));
            }
        }
        g_strfreev(lines);
        g_free(text);
    }
    lib_free(path);
    return list;
}


/** \brief  Write the user's presets
 *
 * \return  TRUE on success
 */
static gboolean user_write(GPtrArray *list)
{
    GString *text = g_string_new(NULL);
    char *path = user_path();
    GError *error = NULL;
    gboolean ok;
    guint i;

    for (i = 0; i < list->len; i++) {
        g_string_append_printf(text, "%s\n", (char *)g_ptr_array_index(list, i));
    }
    ok = g_file_set_contents(path, text->str, (gssize)text->len, &error);
    if (!ok) {
        log_error(LOG_DEFAULT, "Cannot write CRT shader presets to %s: %s", path, error->message);
        g_error_free(error);
    }
    g_string_free(text, TRUE);
    lib_free(path);
    return ok;
}


/** \brief  The user's presets as one text, to see if they changed (g_free() it) */
static char *user_text(GPtrArray *list)
{
    GString *text = g_string_new(NULL);
    guint i;

    for (i = 0; i < list->len; i++) {
        g_string_append_printf(text, "%s\n", (char *)g_ptr_array_index(list, i));
    }
    return g_string_free(text, FALSE);
}


/** \brief  Values part of a line of the user's presets */
static const char *line_values(const char *line)
{
    return strchr(line, '\t') + 1;
}


/** \brief  Name part of a line of the user's presets (g_free() it) */
static char *line_name(const char *line)
{
    return g_strndup(line, (gsize)(strchr(line, '\t') - line));
}


/** \brief  Find one of the user's presets
 *
 * \return  index or -1
 */
static int user_find(GPtrArray *list, const char *name)
{
    size_t len = strlen(name);
    guint i;

    for (i = 0; i < list->len; i++) {
        const char *line = g_ptr_array_index(list, i);

        if (strncmp(line, name, len) == 0 && line[len] == '\t') {
            return (int)i;
        }
    }
    return -1;
}


/* ---- widget -------------------------------------------------------------- */

/* list ids: "own", "b<index>" = built-in, "u<name>" = the user's */

static state_t *get_state(GtkWidget *presets)
{
    return g_object_get_data(G_OBJECT(presets), "State");
}


static void state_free(gpointer data)
{
    state_t *state = data;

    g_free(state->chip);
    g_free(state->listed);
    g_free(state);
}


/** \brief  Show the preset that equals the current settings, or "Own settings" */
static void select_current(state_t *state)
{
    GPtrArray *list = user_read();
    char *id = NULL;
    guint i;
    int k;

    for (i = 0; i < list->len && id == NULL; i++) {
        const char *line = g_ptr_array_index(list, i);

        if (preset_matches(state->chip, line_values(line))) {
            char *name = line_name(line);

            id = g_strdup_printf("u%s", name);
            g_free(name);
        }
    }
    for (k = 0; k < NUM_BUILTIN && id == NULL; k++) {
        if (preset_matches(state->chip, builtin_presets[k].values)) {
            id = g_strdup_printf("b%d", k);
        }
    }
    g_ptr_array_unref(list);

    g_signal_handler_block(state->combo, state->handler);
    if (id == NULL || !gtk_combo_box_set_active_id(GTK_COMBO_BOX(state->combo), id)) {
        gtk_combo_box_set_active_id(GTK_COMBO_BOX(state->combo), "own");
    }
    g_signal_handler_unblock(state->combo, state->handler);
    gtk_widget_set_sensitive(state->delete_button, id != NULL && id[0] == 'u');
    g_free(id);
}


/** \brief  Fill the list */
static void fill_combo(state_t *state)
{
    GtkComboBoxText *combo = GTK_COMBO_BOX_TEXT(state->combo);
    GPtrArray *list = user_read();
    guint i;
    int k;

    g_signal_handler_block(state->combo, state->handler);
    gtk_combo_box_text_remove_all(combo);
    gtk_combo_box_text_append(combo, "own", "Own settings");
    for (k = 0; k < NUM_BUILTIN; k++) {
        char id[16];

        g_snprintf(id, sizeof id, "b%d", k);
        gtk_combo_box_text_append(combo, id, builtin_presets[k].name);
    }
    for (i = 0; i < list->len; i++) {
        char *name = line_name(g_ptr_array_index(list, i));
        char *id = g_strdup_printf("u%s", name);

        gtk_combo_box_text_append(combo, id, name);
        g_free(id);
        g_free(name);
    }
    g_signal_handler_unblock(state->combo, state->handler);
    g_free(state->listed);
    state->listed = user_text(list);
    g_ptr_array_unref(list);
    select_current(state);
}


/** \brief  Are the current settings none of the presets? */
static gboolean current_is_own(state_t *state)
{
    GPtrArray *list = user_read();
    gboolean own = TRUE;
    guint i;
    int k;

    for (i = 0; i < list->len && own; i++) {
        own = !preset_matches(state->chip, line_values(g_ptr_array_index(list, i)));
    }
    for (k = 0; k < NUM_BUILTIN && own; k++) {
        own = !preset_matches(state->chip, builtin_presets[k].values);
    }
    g_ptr_array_unref(list);
    return own;
}


/** \brief  Handler for the 'changed' event of the list: use the preset
 *
 * Unsaved own settings are remembered, "Own settings" brings them back.
 */
static void on_preset_changed(GtkComboBox *combo, gpointer data)
{
    state_t *state = data;
    char *id = g_strdup(gtk_combo_box_get_active_id(combo));
    char *values = NULL;

    if (id == NULL) {
        return;
    }
    if (strcmp(id, "own") == 0) {
        values = own_settings != NULL
                 ? g_strdup(g_hash_table_lookup(own_settings, state->chip)) : NULL;
    } else if (id[0] == 'b') {
        values = g_strdup(builtin_presets[atoi(id + 1)].values);
    } else {
        GPtrArray *list = user_read();
        int i = user_find(list, id + 1);

        if (i >= 0) {
            values = g_strdup(line_values(g_ptr_array_index(list, (guint)i)));
        }
        g_ptr_array_unref(list);
    }
    g_free(id);

    if (values != NULL) {
        if (current_is_own(state)) {
            if (own_settings == NULL) {
                own_settings = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
            }
            g_hash_table_replace(own_settings, g_strdup(state->chip), current_values(state->chip));
        }
        preset_apply(state->chip, values);
        resources_set_int_sprintf("%sFilter", VIDEO_FILTER_GPU, state->chip);
        g_free(values);
        state->applied(state->panel);
    }
    select_current(state);
}


/** \brief  Save the current settings under the name in the entry */
static void on_save(GtkWidget *widget, gpointer data)
{
    state_t *state = data;
    char *name = g_strdup(gtk_entry_get_text(GTK_ENTRY(state->entry)));
    GPtrArray *list;
    char *values;
    char *line;
    int i;

    g_strstrip(g_strdelimit(name, "\t\r\n", ' '));
    if (*name == '\0') {
        gtk_label_set_text(GTK_LABEL(state->message), "Type a name first.");
        g_free(name);
        return;
    }
    for (i = 0; i < NUM_BUILTIN; i++) {
        if (g_ascii_strcasecmp(name, builtin_presets[i].name) == 0) {
            gtk_label_set_text(GTK_LABEL(state->message), "That is a built-in preset, use another name.");
            g_free(name);
            return;
        }
    }

    list = user_read();
    values = current_values(state->chip);
    line = g_strdup_printf("%s\t%s", name, values);
    i = user_find(list, name);
    if (i >= 0) {
        g_free(g_ptr_array_index(list, (guint)i));
        g_ptr_array_index(list, (guint)i) = line;
    } else {
        g_ptr_array_add(list, line);
    }
    if (user_write(list)) {
        fill_combo(state);
        gtk_widget_hide(state->popover);
    } else {
        gtk_label_set_text(GTK_LABEL(state->message), "Could not write the preset file (see the log).");
    }
    g_ptr_array_unref(list);
    g_free(values);
    g_free(name);
}


/** \brief  Handler for the 'clicked' event of "Delete" */
static void on_delete(GtkWidget *button, gpointer data)
{
    state_t *state = data;
    const char *id = gtk_combo_box_get_active_id(GTK_COMBO_BOX(state->combo));

    if (id != NULL && id[0] == 'u') {
        GPtrArray *list = user_read();
        int i = user_find(list, id + 1);

        if (i >= 0) {
            g_ptr_array_remove_index(list, (guint)i);
            user_write(list);
        }
        g_ptr_array_unref(list);
        fill_combo(state);
    }
}


/** \brief  Put the keyboard focus in the name entry
 *
 * \param[in]   entry   entry, with a reference for this call
 */
static gboolean focus_entry(gpointer entry)
{
    if (gtk_widget_get_mapped(GTK_WIDGET(entry))) {
        gtk_widget_grab_focus(GTK_WIDGET(entry));
    }
    g_object_unref(entry);
    return G_SOURCE_REMOVE;
}


/** \brief  Handler for the 'show' event of the "Save as..." popover
 *
 * GTK focuses the Save button when it opens, so the entry has to wait.
 */
static void on_popover_show(GtkWidget *popover, gpointer data)
{
    state_t *state = data;
    const char *id = gtk_combo_box_get_active_id(GTK_COMBO_BOX(state->combo));

    gtk_entry_set_text(GTK_ENTRY(state->entry), id != NULL && id[0] == 'u' ? id + 1 : "");
    gtk_label_set_text(GTK_LABEL(state->message), "The same name overwrites.");
    g_idle_add(focus_entry, g_object_ref(state->entry));
}


/** \brief  Settings were changed elsewhere: update the list and its selection
 *
 * \param[in]   presets widget from crt_shader_presets_create()
 */
void crt_shader_presets_sync(GtkWidget *presets)
{
    select_current(get_state(presets));
}


/** \brief  Presets may have been saved or deleted in another panel: list them again
 *
 * \param[in]   presets widget from crt_shader_presets_create()
 */
void crt_shader_presets_refresh(GtkWidget *presets)
{
    state_t *state = get_state(presets);
    GPtrArray *list = user_read();
    char *text = user_text(list);

    if (g_strcmp0(text, state->listed) != 0) {
        fill_combo(state);
    } else {
        select_current(state);
    }
    g_free(text);
    g_ptr_array_unref(list);
}


/** \brief  All shader settings of a chip as text
 *
 * \param[in]   chip    video chip prefix
 *
 * \return  "Setting=value;..." (g_free() it)
 */
char *crt_shader_presets_current(const char *chip)
{
    return current_values(chip);
}


/** \brief  Create the preset list with "Save as..." and "Delete"
 *
 * \param[in]   chip    video chip prefix
 * \param[in]   applied called with \a panel after a preset was applied
 * \param[in]   panel   argument for \a applied
 *
 * \return  GtkBox
 */
GtkWidget *crt_shader_presets_create(const char *chip, void (*applied)(GtkWidget *),
                                     GtkWidget *panel)
{
    state_t *state = g_new0(state_t, 1);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *save = gtk_menu_button_new();
    GtkWidget *grid = gtk_grid_new();
    GtkWidget *button;

    state->chip = g_strdup(chip);
    state->applied = applied;
    state->panel = panel;
    g_object_set_data_full(G_OBJECT(box), "State", state, state_free);

    gtk_box_pack_start(GTK_BOX(box), gtk_label_new("Preset"), FALSE, FALSE, 0);
    state->combo = gtk_combo_box_text_new();
    gtk_widget_set_tooltip_text(state->combo,
            "The look of a monitor or TV: sets all the shader settings below and turns "
            "the shader on. Change them as you like afterwards. \"Own settings\" brings "
            "back what you had before choosing a preset (until VICE is closed): save it "
            "to keep it.");
    gtk_box_pack_start(GTK_BOX(box), state->combo, TRUE, TRUE, 0);

    /* "Save as..." with a name entry */
    state->popover = gtk_popover_new(save);
    state->entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(state->entry), "Name of the preset");
    button = gtk_button_new_with_label("Save");
    state->message = gtk_label_new(NULL);
    gtk_widget_set_halign(state->message, GTK_ALIGN_START);
    gtk_container_set_border_width(GTK_CONTAINER(grid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
    gtk_grid_set_row_spacing(GTK_GRID(grid), 4);
    gtk_grid_attach(GTK_GRID(grid), state->entry, 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), button, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), state->message, 0, 1, 2, 1);
    gtk_widget_show_all(grid);
    gtk_container_add(GTK_CONTAINER(state->popover), grid);
    g_signal_connect(button, "clicked", G_CALLBACK(on_save), state);
    g_signal_connect(state->entry, "activate", G_CALLBACK(on_save), state);
    g_signal_connect(state->popover, "show", G_CALLBACK(on_popover_show), state);

    gtk_button_set_label(GTK_BUTTON(save), "Save as...");
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(save), state->popover);
    gtk_widget_set_tooltip_text(save, "Save the settings below as a preset of your own.");
    gtk_box_pack_start(GTK_BOX(box), save, FALSE, FALSE, 0);

    state->delete_button = gtk_button_new_with_label("Delete");
    gtk_widget_set_tooltip_text(state->delete_button, "Delete the chosen preset (only your own ones).");
    g_signal_connect(state->delete_button, "clicked", G_CALLBACK(on_delete), state);
    gtk_box_pack_start(GTK_BOX(box), state->delete_button, FALSE, FALSE, 0);

    state->handler = g_signal_connect(state->combo, "changed", G_CALLBACK(on_preset_changed), state);
    fill_combo(state);
    return box;
}
