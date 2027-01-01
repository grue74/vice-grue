/** \file   sidfilterpresets.c
 * \brief   Saved SID filter settings ("My settings")
 *
 * Every filter-related resource, saved under a name to sidfilter-presets.txt
 * in the user configuration directory, one per line:
 *     name<TAB>Resource=value;Resource=value;...
 * The SID engine and model are not part of a preset. Used by the VSID SID
 * panel and the Settings > Audio > SID page; both see the same presets.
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
#include <glib/gstdio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "archdep.h"
#include "lib.h"
#include "log.h"
#include "resources.h"
#include "util.h"
#include "vice_gtk3.h"

#include "sid.h"
#include "sound.h"

#include "sidfilterpresets.h"
#include "vsidmixerwidget.h"
#include "sidprofilefile.h"


/** \brief  Resources stored in a preset (those not in this build are skipped) */
static const char *preset_resources[] = {
    "SidFilters",
    "SidResidPassband", "SidResidGain", "SidResidFilterBias",
    "SidResid8580Passband", "SidResid8580Gain", "SidResid8580FilterBias",
    "SidResid6581FilterCurve", "SidResid6581FilterRange", "SidResid8580FilterCurve",
    "SidResid6581OldCaps", "SidResidCombinedWaveformStrength",
    "SidResidFilterC1", "SidResidFilterC2", "SidResid6581DacRatio",
    "SidResid6581Snake", "SidResidResonanceStrength", "SidResid6581OpampGain",
    "SidResid6581ResonanceQ", "SidResid6581WaveOffset", "SidResid6581VoiceRange",
    "SidResid6581SummerSpread", "SidResid6581MixerSpread",
    "SidResid6581SwitchDC", "SidResid6581VolumeSteps",
    "SidResid6581CurveK0", "SidResid6581CurveK1", "SidResid6581CurveK2",
    "SidResid6581CurveK3", "SidResid6581CurveK4", "SidResid6581CurveK5",
    "SidResid6581CurveK6", "SidResid6581CurveK7", "SidResid6581CurveK8",
    "SidResid6581DacSlope", "SidResid6581VthOffset", "SidResid6581OpampLoad",
    "SidResid6581VolumeDiv", "SidResid6581OutputStage", "SidResid6581OutputBody",
    "SidResid6581VoiceDC", "SidResid6581SummerShift", "SidResid6581DacSaturation",
    "SidResid6581LeakLevel", "SidResid6581LeakEnv0",
    "SidResid8580Resonance", "SidResid8580SwitchDC", "SidResid8580SampleLevel",
    NULL
};

#define MAX_PRESETS 64

static char *preset_names[MAX_PRESETS];
static char *preset_values[MAX_PRESETS];
static int preset_count = 0;

/** \brief  Name of the preset loaded or saved last (shown selected) */
static char *preset_current = NULL;

/** \brief  Path of the preset file (lib_free() it) */
static char *preset_path(void)
{
    return util_join_paths(archdep_user_config_path(), "sidfilter-presets.txt", NULL);
}

static void presets_clear(void)
{
    int i;

    for (i = 0; i < preset_count; i++) {
        lib_free(preset_names[i]);
        lib_free(preset_values[i]);
    }
    preset_count = 0;
}

/** \brief  Read the preset file */
static void presets_read(void)
{
    char *path = preset_path();
    FILE *fp;
    char line[2048];

    presets_clear();
    fp = fopen(path, "r");
    lib_free(path);
    if (fp == NULL) {
        return;
    }
    while (preset_count < MAX_PRESETS && fgets(line, sizeof line, fp) != NULL) {
        char *tab = strchr(line, '\t');
        size_t len = strlen(line);

        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
            line[--len] = '\0';
        }
        if (tab == NULL || tab == line) {
            continue;
        }
        *tab = '\0';
        preset_names[preset_count] = lib_strdup(line);
        preset_values[preset_count] = lib_strdup(tab + 1);
        preset_count++;
    }
    fclose(fp);
}

/** \brief  Write the preset file
 *
 * \return  TRUE on success
 */
static gboolean presets_write(void)
{
    char *path = preset_path();
    FILE *fp = fopen(path, "w");
    int i;

    if (fp == NULL) {
        log_error(LOG_DEFAULT, "Cannot write SID filter presets to %s", path);
        lib_free(path);
        return FALSE;
    }
    lib_free(path);
    for (i = 0; i < preset_count; i++) {
        fprintf(fp, "%s\t%s\n", preset_names[i], preset_values[i]);
    }
    fclose(fp);
    return TRUE;
}

/** \brief  Current values of the preset resources as "Res=val;Res=val" */
static char *presets_capture(void)
{
    GString *str = g_string_new(NULL);
    char *result;
    int i;

    for (i = 0; preset_resources[i] != NULL; i++) {
        int value;

        if (resources_query_type(preset_resources[i]) != RES_INTEGER) {
            continue;
        }
        if (resources_get_int(preset_resources[i], &value) == 0) {
            g_string_append_printf(str, "%s%s=%d", str->len ? ";" : "", preset_resources[i], value);
        }
    }
    result = lib_strdup(str->str);
    g_string_free(str, TRUE);
    return result;
}

/** \brief  Set the resources of a preset ("Res=val;Res=val")
 *
 * Resources the preset doesn't name (saved before they existed) are set to
 * their defaults, so a preset always gives the same sound.
 */
static void presets_apply(const char *values)
{
    gchar **pairs = g_strsplit(values, ";", -1);
    int i;

    for (i = 0; preset_resources[i] != NULL; i++) {
        size_t len = strlen(preset_resources[i]);
        const char *p = values;
        int named = 0;
        int def;

        while (p != NULL && *p != '\0') {
            if (strncmp(p, preset_resources[i], len) == 0 && p[len] == '=') {
                named = 1;
                break;
            }
            p = strchr(p, ';');
            if (p != NULL) {
                p++;
            }
        }
        if (!named && resources_query_type(preset_resources[i]) == RES_INTEGER
                && sid_residfp_profile_base(preset_resources[i], &def) == 0) {
            resources_set_int(preset_resources[i], def);
        }
    }

    for (i = 0; pairs[i] != NULL; i++) {
        gchar *eq = strchr(pairs[i], '=');
        int k;

        if (eq == NULL) {
            continue;
        }
        *eq = '\0';
        /* only the resources a preset may set */
        for (k = 0; preset_resources[k] != NULL; k++) {
            if (strcmp(preset_resources[k], pairs[i]) == 0) {
                if (resources_query_type(pairs[i]) == RES_INTEGER) {
                    resources_set_int(pairs[i], atoi(eq + 1));
                }
                break;
            }
        }
    }
    g_strfreev(pairs);
}

static int presets_find(const char *name)
{
    int i;

    for (i = 0; i < preset_count; i++) {
        if (strcmp(preset_names[i], name) == 0) {
            return i;
        }
    }
    return -1;
}

static void set_current_preset(const char *name)
{
    if (preset_current != NULL) {
        lib_free(preset_current);
    }
    preset_current = (name != NULL) ? lib_strdup(name) : NULL;
}


/* ---- widget -------------------------------------------------------------- */

typedef void (*loaded_cb_t)(void);

static GtkWidget *get_child(GtkWidget *grid, const char *key)
{
    return GTK_WIDGET(g_object_get_data(G_OBJECT(grid), key));
}

static void set_status(GtkWidget *grid, const char *text)
{
    gtk_label_set_text(GTK_LABEL(get_child(grid, "status")), text);
}

static void on_preset_changed(GtkComboBox *combo, gpointer grid);

/** \brief  Fill the list from the preset file, selecting the current one */
static void refill_combo(GtkWidget *grid)
{
    GtkWidget *combo = get_child(grid, "combo");
    gulong handler = GPOINTER_TO_SIZE(g_object_get_data(G_OBJECT(grid), "handler"));
    char id[16];
    int i;

    presets_read();
    g_signal_handler_block(combo, handler);
    gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(combo));
    for (i = 0; i < preset_count; i++) {
        g_snprintf(id, sizeof id, "%d", i);
        gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo), id, preset_names[i]);
        if (preset_current != NULL && strcmp(preset_current, preset_names[i]) == 0) {
            gtk_combo_box_set_active_id(GTK_COMBO_BOX(combo), id);
        }
    }
    g_signal_handler_unblock(combo, handler);
    gtk_widget_set_tooltip_text(combo, preset_count > 0
            ? "Choose saved filter settings to load them"
            : "No saved filter settings yet: type a name below and press Save");
}

/** \brief  A preset was chosen in the list: load it */
static void on_preset_changed(GtkComboBox *combo, gpointer grid)
{
    gchar *name = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(combo));
    loaded_cb_t cb;
    int i;

    if (name == NULL) {
        return;
    }
    presets_read();
    i = presets_find(name);
    if (i >= 0) {
        presets_apply(preset_values[i]);
        set_current_preset(name);
        gtk_entry_set_text(GTK_ENTRY(get_child(grid, "entry")), name);
        set_status(grid, "Loaded.");
        cb = (loaded_cb_t)g_object_get_data(G_OBJECT(grid), "loaded");
        if (cb != NULL) {
            cb();
        }
    }
    g_free(name);
}

/** \brief  Save the current settings under the name in the entry */
static void on_preset_save(GtkWidget *widget, gpointer grid)
{
    gchar *name = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(get_child(grid, "entry")))));
    char *values;
    char *p;
    int i;

    /* a name is one line without tabs */
    for (p = name; *p != '\0'; p++) {
        if (*p == '\t' || *p == '\n' || *p == '\r') {
            *p = ' ';
        }
    }
    presets_read();
    if (*name == '\0') {
        g_free(name);
        name = g_strdup_printf("My filter %d", preset_count + 1);
    }

    values = presets_capture();
    i = presets_find(name);
    if (i >= 0) {
        lib_free(preset_values[i]);
        preset_values[i] = values;
    } else if (preset_count < MAX_PRESETS) {
        preset_names[preset_count] = lib_strdup(name);
        preset_values[preset_count] = values;
        preset_count++;
    } else {
        lib_free(values);
        set_status(grid, "No room for more presets; delete one first.");
        g_free(name);
        return;
    }
    if (presets_write()) {
        set_current_preset(name);
        gtk_entry_set_text(GTK_ENTRY(get_child(grid, "entry")), name);
        refill_combo(grid);
        set_status(grid, "Saved.");
    } else {
        set_status(grid, "Could not write the preset file (see the log).");
    }
    g_free(name);
}

/** \brief  Delete the preset selected in the list */
static void on_preset_delete(GtkWidget *button, gpointer grid)
{
    gchar *name = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(get_child(grid, "combo")));
    int i;

    if (name == NULL) {
        set_status(grid, "Choose a preset to delete.");
        return;
    }
    presets_read();
    i = presets_find(name);
    if (i >= 0) {
        lib_free(preset_names[i]);
        lib_free(preset_values[i]);
        for (; i < preset_count - 1; i++) {
            preset_names[i] = preset_names[i + 1];
            preset_values[i] = preset_values[i + 1];
        }
        preset_count--;
        presets_write();
    }
    set_current_preset(NULL);
    refill_combo(grid);
    set_status(grid, "Deleted.");
    g_free(name);
}

GtkWidget *sid_filter_presets_widget_create(void (*on_loaded)(void))
{
    GtkWidget *grid;
    GtkWidget *combo;
    GtkWidget *entry;
    GtkWidget *button;
    GtkWidget *status;
    gulong handler;

    grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(grid), 4);
    gtk_grid_set_row_spacing(GTK_GRID(grid), 2);
    gtk_widget_set_hexpand(grid, TRUE);
    g_object_set_data(G_OBJECT(grid), "loaded", (gpointer)on_loaded);

    combo = gtk_combo_box_text_new();
    gtk_widget_set_hexpand(combo, TRUE);
    g_object_set_data(G_OBJECT(grid), "combo", combo);
    button = gtk_button_new_with_label("Delete");
    gtk_widget_set_tooltip_text(button, "Delete the chosen settings");
    g_signal_connect(button, "clicked", G_CALLBACK(on_preset_delete), grid);
    gtk_grid_attach(GTK_GRID(grid), combo, 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), button, 1, 0, 1, 1);

    entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "Name for the current settings");
    gtk_widget_set_hexpand(entry, TRUE);
    if (preset_current != NULL) {
        gtk_entry_set_text(GTK_ENTRY(entry), preset_current);
    }
    g_object_set_data(G_OBJECT(grid), "entry", entry);
    button = gtk_button_new_with_label("Save");
    gtk_widget_set_tooltip_text(button,
            "Save all filter settings (sliders, caps, DAC kink, snake, resonance,"
            " filter on/off) under this name. The same name overwrites.");
    g_signal_connect(button, "clicked", G_CALLBACK(on_preset_save), grid);
    g_signal_connect(entry, "activate", G_CALLBACK(on_preset_save), grid);
    gtk_grid_attach(GTK_GRID(grid), entry, 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), button, 1, 1, 1, 1);

    status = gtk_label_new(NULL);
    gtk_widget_set_halign(status, GTK_ALIGN_START);
    g_object_set_data(G_OBJECT(grid), "status", status);
    gtk_grid_attach(GTK_GRID(grid), status, 0, 2, 2, 1);

    handler = g_signal_connect(combo, "changed", G_CALLBACK(on_preset_changed), grid);
    g_object_set_data(G_OBJECT(grid), "handler", GSIZE_TO_POINTER(handler));
    refill_combo(grid);

    gtk_widget_show_all(grid);
    return grid;
}


#ifdef HAVE_RESIDFP
/** \brief  A reSIDfp 6581 chip profile: a name and its filter values
 *
 * The values are "Resource=value;..." like a saved filter setting; every
 * resource of profile_resources[] the profile doesn't name is set to its
 * default, so a profile always gives the same sound. Only reSIDfp 6581
 * values (and the capacitors) are touched, not the 8580 or reSID ones.
 */
typedef struct {
    const char *name;
    const char *values;
} chip_profile_t;

/** \brief  A profile in the list: a built-in one or an imported file */
typedef struct {
    char *name;         /**< shown name */
    char *values;       /**< "Resource=value;..." */
    char *path;         /**< imported: its file in the profile folder, else NULL */
    char *chip;         /**< imported: chip markings, or NULL */
    char *description;  /**< imported: description, or NULL */
} profile_entry_t;

/** \brief  Built-in and imported profiles (rebuilt by profiles_rebuild()) */
static GPtrArray *profile_list = NULL;

/** \brief  Name of the last selected profile (shared by the settings page and
 *          VSID), or NULL */
static char *chip_profile_selected = NULL;

/** \brief  Remember SID #1's profile, also for the next run (SidProfile) */
static void chip_profile_remember(const char *name)
{
    g_free(chip_profile_selected);
    chip_profile_selected = g_strdup(name);
    resources_set_string("SidProfile", name != NULL ? name : "");
}

/** \brief  After a start: SID #1's profile of the last run (SidProfile) */
static void chip_profile_recall(void)
{
    const char *name = NULL;

    if (chip_profile_selected == NULL
            && resources_get_string("SidProfile", &name) == 0
            && name != NULL && *name != '\0') {
        chip_profile_selected = g_strdup(name);
    }
}

/** \brief  Folder of the last imported or exported profile file (this run
 *          only), or NULL: the Import/Export file dialogs open there */
static char *profile_last_dir = NULL;

/** \brief  Remember the folder of \a filename for the next file dialog */
static void profile_last_dir_update(const char *filename)
{
    g_free(profile_last_dir);
    profile_last_dir = g_path_get_dirname(filename);
}

/** \brief  Resources a chip profile sets */
static const char * const profile_resources[] = {
    "SidResid6581FilterCurve", "SidResid6581FilterRange", "SidResid6581DacRatio",
    "SidResid6581Snake", "SidResid6581OpampGain", "SidResid6581ResonanceQ",
    "SidResid6581WaveOffset", "SidResid6581VoiceRange", "SidResid6581SummerSpread",
    "SidResid6581MixerSpread", "SidResidResonanceStrength",
    "SidResidCombinedWaveformStrength", "SidResidFilterC1", "SidResidFilterC2",
    "SidResid6581CurveK0", "SidResid6581CurveK1", "SidResid6581CurveK2",
    "SidResid6581CurveK3", "SidResid6581CurveK4", "SidResid6581CurveK5",
    "SidResid6581CurveK6", "SidResid6581CurveK7", "SidResid6581CurveK8",
    "SidResid6581DacSlope", "SidResid6581VthOffset", "SidResid6581OpampLoad",
    "SidResid6581VolumeDiv", "SidResid6581OutputStage", "SidResid6581OutputBody",
    "SidResid6581VoiceDC", "SidResid6581SummerShift", "SidResid6581DacSaturation",
    "SidResid6581LeakLevel", "SidResid6581LeakEnv0",
    "SidResid6581OldCaps",  /* level 3: the SX-64's 2200 pF caps */
    "SidResid6581SwitchDC", "SidResid6581VolumeSteps",  /* level 4: $D418 sample levels */
    NULL
};

/** \brief  Chip profiles, fitted to recordings of real chips
 *
 * Each one is a real chip, fitted with the fork's fit tools
 * (vice/out/fitwork) to its recording of the frame-exact SID test program.
 */
static const chip_profile_t chip_profiles[] = {
    { "reSIDfp stock", "" },
#include "../../../lib/libresidfp/src/chip_profiles_6581.inc"
    { NULL, NULL }
};

/** \brief  Value a profile gives a resource
 *
 * \param[in]   values      profile values ("Res=val;...")
 * \param[in]   resource    resource name
 * \param[out]  value       the value (named, or the resource's default)
 *
 * \return  0 on success, -1 if the resource doesn't exist in this build
 */
static int chip_profile_value(const char *values, const char *resource, int *value)
{
    size_t len = strlen(resource);
    const char *p = values;

    while (p != NULL && *p != '\0') {
        if (strncmp(p, resource, len) == 0 && p[len] == '=') {
            *value = atoi(p + len + 1);
            return 0;
        }
        p = strchr(p, ';');
        if (p != NULL) {
            p++;
        }
    }
    if (resources_query_type(resource) != RES_INTEGER) {
        return -1;
    }
    /* stock reSIDfp's value, not the factory default (the average chip) */
    return sid_residfp_profile_base(resource, value);
}

/** \brief  Set the resources of a chip profile */
static void chip_profile_apply(const char *values)
{
    int i;
    int value;

    for (i = 0; profile_resources[i] != NULL; i++) {
        if (chip_profile_value(values, profile_resources[i], &value) == 0) {
            resources_set_int(profile_resources[i], value);
        }
    }
}

/** \brief  Whether the resources are still those of a chip profile */
static gboolean chip_profile_matches(const char *values)
{
    int i;
    int value;
    int current;

    for (i = 0; profile_resources[i] != NULL; i++) {
        if (chip_profile_value(values, profile_resources[i], &value) == 0
                && resources_get_int(profile_resources[i], &current) == 0
                && current != value) {
            return FALSE;
        }
    }
    return TRUE;
}

/** \brief  Set a profile's resources, all or nothing (for imported profiles)
 *
 * Every resource the profile names must exist in this build, and each value
 * must stick (a resource that refuses or clamps a value fails the profile).
 * On failure the old values are restored.
 *
 * \param[in]   values  profile values ("Res=val;...")
 * \param[out]  error   why it failed (g_free() it), or NULL
 *
 * \return  TRUE when set
 */
static gboolean chip_profile_apply_checked(const char *values, char **error)
{
    int old[G_N_ELEMENTS(profile_resources)];
    gboolean have[G_N_ELEMENTS(profile_resources)];
    gchar **pairs = g_strsplit(values, ";", -1);
    gboolean ok = TRUE;
    int i;

    *error = NULL;
    /* named resources this build doesn't have: refuse before changing anything */
    for (i = 0; pairs[i] != NULL && ok; i++) {
        gchar *eq = strchr(pairs[i], '=');

        if (eq != NULL) {
            *eq = '\0';
            if (resources_query_type(pairs[i]) != RES_INTEGER) {
                *error = g_strdup_printf("this VICE has no setting %s", pairs[i]);
                ok = FALSE;
            }
        }
    }
    g_strfreev(pairs);
    if (!ok) {
        return FALSE;
    }

    for (i = 0; profile_resources[i] != NULL; i++) {
        have[i] = (resources_get_int(profile_resources[i], &old[i]) == 0);
    }
    for (i = 0; profile_resources[i] != NULL && ok; i++) {
        int value;
        int now;

        if (!have[i] || chip_profile_value(values, profile_resources[i], &value) != 0) {
            continue;
        }
        if (resources_set_int(profile_resources[i], value) != 0
                || resources_get_int(profile_resources[i], &now) != 0 || now != value) {
            *error = g_strdup_printf("this VICE does not accept %s = %d", profile_resources[i], value);
            ok = FALSE;
        }
    }
    if (!ok) {
        for (i = 0; profile_resources[i] != NULL; i++) {
            if (have[i]) {
                resources_set_int(profile_resources[i], old[i]);
            }
        }
    }
    return ok;
}

static void profile_entry_free(gpointer data)
{
    profile_entry_t *e = data;

    g_free(e->name);
    g_free(e->values);
    g_free(e->path);
    g_free(e->chip);
    g_free(e->description);
    g_free(e);
}

/** \brief  Folder of the imported profiles (g_free() it) */
static char *profile_dir(void)
{
    return g_build_filename(archdep_user_config_path(), "sidprofiles", NULL);
}

/** \brief  Index of a profile by name, or -1 */
static int profile_find(const char *name)
{
    guint i;

    for (i = 0; name != NULL && i < profile_list->len; i++) {
        if (strcmp(((profile_entry_t *)g_ptr_array_index(profile_list, i))->name, name) == 0) {
            return (int)i;
        }
    }
    return -1;
}


/** \brief  Check a parsed profile against this build
 *
 * \return  NULL when usable, else why not (g_free() it)
 */
static char *profile_check_build(const sid_profile_file_t *p)
{
    gchar **pairs;
    char *error = NULL;
    int i;

    pairs = g_strsplit(p->values, ";", -1);
    for (i = 0; pairs[i] != NULL && error == NULL; i++) {
        gchar *eq = strchr(pairs[i], '=');

        if (eq != NULL) {
            *eq = '\0';
            if (resources_query_type(pairs[i]) != RES_INTEGER) {
                error = g_strdup_printf("this VICE has no setting %s", pairs[i]);
            }
        }
    }
    g_strfreev(pairs);
    return error;
}

/** \brief  Add an imported profile to the list
 *
 * One of the same name (a built-in profile too) is replaced in its place: an
 * imported file overrides the built-in profile until the file is deleted.
 */
static void profile_list_add_imported(const sid_profile_file_t *p, const char *path)
{
    profile_entry_t *e = g_new0(profile_entry_t, 1);
    int old = profile_find(p->name);

    e->name = g_strdup(p->name);
    e->values = g_strdup(p->values);
    e->path = g_strdup(path);
    e->chip = g_strdup(p->chip);
    e->description = g_strdup(p->description);
    if (old >= 0) {
        profile_entry_free(g_ptr_array_index(profile_list, old));
        g_ptr_array_index(profile_list, old) = e;
    } else {
        g_ptr_array_add(profile_list, e);
    }
}

/** \brief  Build the list: built-in profiles, then the valid imported files
 *
 * The folder is read again every time, so files copied there by hand, or
 * left there by a newer VICE, are checked like an import: a file this build
 * can't use is skipped (with a log line), never applied in part.
 */
static void profiles_rebuild(void)
{
    char *dir = profile_dir();
    GDir *d;
    const char *fname;
    GPtrArray *files;
    guint k;
    int i;

    if (profile_list != NULL) {
        g_ptr_array_free(profile_list, TRUE);
    }
    profile_list = g_ptr_array_new_with_free_func(profile_entry_free);
    for (i = 0; chip_profiles[i].name != NULL; i++) {
        profile_entry_t *e = g_new0(profile_entry_t, 1);

        e->name = g_strdup(chip_profiles[i].name);
        e->values = g_strdup(chip_profiles[i].values);
        g_ptr_array_add(profile_list, e);
    }

    d = g_dir_open(dir, 0, NULL);
    if (d == NULL) {
        g_free(dir);
        return;
    }
    files = g_ptr_array_new_with_free_func(g_free);
    while ((fname = g_dir_read_name(d)) != NULL) {
        if (g_str_has_suffix(fname, ".xml")) {
            g_ptr_array_add(files, g_strdup(fname));
        }
    }
    g_dir_close(d);
    g_ptr_array_sort(files, (GCompareFunc)g_ascii_strcasecmp);   /* stable order */
    for (k = 0; k < files->len; k++) {
        char *path = g_build_filename(dir, (char *)g_ptr_array_index(files, k), NULL);
        char *error = NULL;
        sid_profile_file_t *p = sid_profile_file_load(path, profile_resources,
                                                      SID_PROFILE_LEVEL, &error);

        if (p != NULL) {
            error = profile_check_build(p);
        }
        if (error != NULL) {
            log_warning(LOG_DEFAULT, "SID profile %s skipped: %s", path, error);
        } else {
            profile_list_add_imported(p, path);
        }
        g_free(error);
        sid_profile_file_free(p);
        g_free(path);
    }
    g_ptr_array_free(files, TRUE);
    g_free(dir);
}

/** \brief  File name for an imported profile: its name, made safe */
static char *profile_file_name(const char *name)
{
    GString *s = g_string_new(NULL);
    const char *c;

    for (c = name; *c != '\0'; c++) {
        g_string_append_c(s, (g_ascii_isalnum(*c) || *c == '-' || *c == '.') ? *c : '_');
    }
    g_string_append(s, ".xml");
    return g_string_free(s, FALSE);
}

/** \brief  Fill a combo's model from the list, selecting \a select (or none) */
static void chip_profile_combo_fill(GtkWidget *combo, const char *select)
{
    /* column 0: the profile's name (looked up on change), 1: shown text */
    GtkListStore *model = gtk_list_store_new(2, G_TYPE_STRING, G_TYPE_STRING);
    gulong handler = GPOINTER_TO_SIZE(g_object_get_data(G_OBJECT(combo), "handler"));
    int active = -1;
    guint i;

    for (i = 0; i < profile_list->len; i++) {
        profile_entry_t *e = g_ptr_array_index(profile_list, i);
        GtkTreeIter iter;
        char *shown = (e->path != NULL) ? g_strdup_printf("%s (imported)", e->name)
                                        : g_strdup(e->name);

        gtk_list_store_append(model, &iter);
        gtk_list_store_set(model, &iter, 0, e->name, 1, shown, -1);
        g_free(shown);
        if (select != NULL && strcmp(e->name, select) == 0) {
            active = (int)i;
        }
    }
    if (handler != 0) {
        g_signal_handler_block(combo, handler);
    }
    gtk_combo_box_set_model(GTK_COMBO_BOX(combo), GTK_TREE_MODEL(model));
    g_object_unref(model);
    gtk_combo_box_set_active(GTK_COMBO_BOX(combo), active);
    if (handler != 0) {
        g_signal_handler_unblock(combo, handler);
    }
}

/** \brief  Tooltip of the profile list (the chosen imported profile's info) */
static void chip_profile_set_tooltip(GtkWidget *combo, const profile_entry_t *e)
{
    char *dir = profile_dir();
    GString *info = g_string_new(NULL);
    char *text;

    if (e != NULL && e->chip != NULL) {
        g_string_append_printf(info, "\n\n%s", e->chip);
    }
    if (e != NULL && e->description != NULL) {
        g_string_append_printf(info, "%s%s", info->len ? "\n" : "\n\n", e->description);
    }
    text = g_strdup_printf(
            "Filter settings fitted to recordings of real 6581 chips. Sets every "
            "reSIDfp 6581 filter value (not the 8580 or reSID ones); change any of "
            "them afterwards, or save your own as a filter setting.%s\n\n"
            "Import profile... (below the list) adds a profile file (.xml); "
            "Export profile... saves a SID's settings as one, to share. Imported "
            "profiles are kept in\n%s\n"
            "(delete a file there to remove it; an imported profile with the name "
            "of a built-in one replaces it until then).", info->str, dir);
    gtk_widget_set_tooltip_text(combo, text);
    g_free(text);
    g_string_free(info, TRUE);
    g_free(dir);
}

/** \brief chip profile drop down list (changed)
 *
 * Sets the profile's filter values and shows them on the page's sliders.
 */
static void on_chip_profile_changed(GtkComboBox *self, gpointer data)
{
    GtkTreeIter iter;

    if (gtk_combo_box_get_active_iter(self, &iter)) {
        GtkTreeModel *model = gtk_combo_box_get_model(self);
        gchar        *name = NULL;
        int           index;

        /* by name: another open list may have rebuilt the profile list since */
        gtk_tree_model_get(model, &iter, 0, &name, -1);
        index = profile_find(name);
        g_free(name);
        if (index >= 0) {
            profile_entry_t *e = g_ptr_array_index(profile_list, index);
            void (*on_applied)(void) = g_object_get_data(G_OBJECT(self), "on-applied");
            char *error = NULL;

            if (e->path != NULL) {
                if (!chip_profile_apply_checked(e->values, &error)) {
                    GtkWidget *top = gtk_widget_get_toplevel(GTK_WIDGET(self));

                    vice_gtk3_message_error(GTK_IS_WINDOW(top) ? GTK_WINDOW(top) : NULL,
                                            "SID profile", "Cannot use \"%s\": %s.",
                                            e->name, error);
                    g_free(error);
                    return;
                }
            } else {
                chip_profile_apply(e->values);
            }
            chip_profile_remember(e->name);   /* remember selected profile */
            chip_profile_set_tooltip(GTK_WIDGET(self), e);
            if (on_applied != NULL) {
                on_applied();
            }
        }
    }
}

/** \brief  Parent window for dialogs of a widget (or NULL) */
static GtkWindow *parent_of(GtkWidget *widget)
{
    GtkWidget *top = gtk_widget_get_toplevel(widget);

    return GTK_IS_WINDOW(top) ? GTK_WINDOW(top) : NULL;
}

/** \brief  A name not in the list yet: "name (2)", "name (3)", ... */
static char *profile_free_name(const char *name)
{
    int n;

    for (n = 2; n < 1000; n++) {
        char *alt = g_strdup_printf("%s (%d)", name, n);

        if (profile_find(alt) < 0) {
            return alt;
        }
        g_free(alt);
    }
    return g_strdup(name);
}

/** \brief  Responses of the name dialog */
enum {
    NAME_REPLACE = 1,   /**< replace the profile of the same name */
    NAME_NEW            /**< use the name typed in the entry */
};

/** \brief  Ask what to do when an imported profile's name is taken
 *
 * \param[in]       parent  parent window
 * \param[in,out]   name    the name (g_free()d and replaced on NAME_NEW)
 *
 * \return  NAME_REPLACE, NAME_NEW or 0 (cancelled)
 */
static int ask_name_taken(GtkWindow *parent, char **name)
{
    for (;;) {
        int idx = profile_find(*name);
        gboolean builtin = idx >= 0
            && ((profile_entry_t *)g_ptr_array_index(profile_list, idx))->path == NULL;
        GtkWidget *dialog;
        GtkWidget *content;
        GtkWidget *label;
        GtkWidget *entry;
        char *text;
        char *proposed;
        int response;

        if (idx < 0) {
            return NAME_NEW;
        }
        dialog = gtk_dialog_new_with_buttons("Import SID profile", parent,
                                             GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
                                             "Cancel", GTK_RESPONSE_CANCEL,
                                             "Replace", NAME_REPLACE,
                                             "Import with the new name", NAME_NEW,
                                             NULL);
        content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
        gtk_container_set_border_width(GTK_CONTAINER(content), 12);
        gtk_box_set_spacing(GTK_BOX(content), 8);
        text = g_strdup_printf(builtin
                ? "There is already a built-in profile called \"%s\".\n\n"
                  "Replace: the imported one takes its place (delete its file in the\n"
                  "profile folder to get the built-in one back).\n"
                  "Or import it under another name:"
                : "A profile called \"%s\" was imported before.\n\n"
                  "Replace: the new file takes its place.\n"
                  "Or import it under another name:", *name);
        label = gtk_label_new(text);
        g_free(text);
        gtk_label_set_xalign(GTK_LABEL(label), 0.0f);
        entry = gtk_entry_new();
        gtk_entry_set_max_length(GTK_ENTRY(entry), SID_PROFILE_MAX_NAME);
        proposed = profile_free_name(*name);
        gtk_entry_set_text(GTK_ENTRY(entry), proposed);
        g_free(proposed);
        gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
        gtk_dialog_set_default_response(GTK_DIALOG(dialog), NAME_NEW);
        gtk_box_pack_start(GTK_BOX(content), label, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(content), entry, FALSE, FALSE, 0);
        gtk_widget_show_all(dialog);
        response = gtk_dialog_run(GTK_DIALOG(dialog));
        if (response == NAME_NEW) {
            char *typed = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(entry))));

            gtk_widget_destroy(dialog);
            if (*typed == '\0') {
                g_free(typed);
                continue;
            }
            g_free(*name);
            *name = typed;
            continue;       /* taken as well? ask again */
        }
        gtk_widget_destroy(dialog);
        return response == NAME_REPLACE ? NAME_REPLACE : 0;
    }
}

/** \brief  SID #1's profile lists that exist now (an import shows in all) */
static GSList *chip_combos = NULL;

/** \brief  A SID #1 profile list is gone */
static void on_chip_combo_destroy(GtkWidget *combo, gpointer data)
{
    chip_combos = g_slist_remove(chip_combos, combo);
}

/** \brief  Import dialog closed: check, apply to SID #1 and keep the profile
 *
 * \param[in]   button  the Import... button (referenced while the dialog is
 *                      open), with the host's "on-applied" callback
 */
static void on_import_file(GtkDialog *dialog, gchar *filename, gpointer button)
{
    GtkWindow *parent = parent_of(GTK_WIDGET(button));
    GSList *l;
    sid_profile_file_t *p = NULL;
    char *error = NULL;
    char *base = NULL;
    char *dir = NULL;
    char *dest = NULL;
    char *xml = NULL;
    int idx;

    gtk_widget_destroy(GTK_WIDGET(dialog));
    if (filename == NULL) {
        g_object_unref(button);
        return;
    }
    profile_last_dir_update(filename);
    base = g_path_get_basename(filename);
    p = sid_profile_file_load(filename, profile_resources, SID_PROFILE_LEVEL, &error);
    if (p != NULL) {
        error = profile_check_build(p);
    }
    if (error != NULL) {
        vice_gtk3_message_error(parent, "Import SID profile",
                                "Cannot import %s: %s.\n\nNothing was changed.", base, error);
        goto done;
    }

    /* the name is taken: replace that profile, or use another name */
    profiles_rebuild();
    if (profile_find(p->name) >= 0 && ask_name_taken(parent, &p->name) == 0) {
        goto done;
    }
    if (!chip_profile_apply_checked(p->values, &error)) {
        vice_gtk3_message_error(parent, "Import SID profile",
                                "Cannot import %s: %s.\n\nNothing was changed.", base, error);
        goto done;
    }

    /* keep it, as written by us (the chosen name, no stray content) */
    dir = profile_dir();
    g_mkdir_with_parents(dir, 0755);
    idx = profile_find(p->name);
    if (idx >= 0 && ((profile_entry_t *)g_ptr_array_index(profile_list, idx))->path != NULL) {
        dest = g_strdup(((profile_entry_t *)g_ptr_array_index(profile_list, idx))->path);
    } else {
        char *fname = profile_file_name(p->name);
        int n;

        dest = g_build_filename(dir, fname, NULL);
        for (n = 2; g_file_test(dest, G_FILE_TEST_EXISTS) && n < 1000; n++) {
            char *alt = g_strdup_printf("%.*s-%d.xml", (int)strlen(fname) - 4, fname, n);

            g_free(dest);
            dest = g_build_filename(dir, alt, NULL);
            g_free(alt);
        }
        g_free(fname);
    }
    xml = sid_profile_file_to_xml(p);
    {
        GError *err = NULL;

        if (!g_file_set_contents(dest, xml, -1, &err)) {
            vice_gtk3_message_error(parent, "Import SID profile",
                                    "The profile \"%s\" is set, but it could not be kept "
                                    "for later: %s", p->name, err->message);
            g_error_free(err);
        } else {
            log_message(LOG_DEFAULT, "SID profile \"%s\" imported to %s", p->name, dest);
        }
    }
    profiles_rebuild();
    chip_profile_remember(p->name);
    idx = profile_find(p->name);
    for (l = chip_combos; l != NULL; l = l->next) {
        chip_profile_combo_fill(GTK_WIDGET(l->data), chip_profile_selected);
        chip_profile_set_tooltip(GTK_WIDGET(l->data),
                                 idx >= 0 ? g_ptr_array_index(profile_list, idx) : NULL);
    }
    {
        void (*on_applied)(void) = g_object_get_data(G_OBJECT(button), "on-applied");

        if (on_applied != NULL) {
            on_applied();
        }
    }
done:
    g_free(xml);
    g_free(dest);
    g_free(dir);
    g_free(base);
    g_free(error);
    g_free(filename);
    sid_profile_file_free(p);
    g_object_unref(button);     /* taken when the dialog opened */
}

/** \brief  "Import..." button: choose a profile file */
static void on_import_clicked(GtkWidget *button, gpointer data)
{
    static const char *patterns[] = { "*.xml", NULL };
    GtkWidget *dialog;

    /* the VSID panel may be rebuilt while the dialog is open: keep the button
     * alive until on_import_file() (also called on cancel) drops it */
    g_object_ref(button);
    dialog = vice_gtk3_open_file_dialog("Import a SID chip profile",
                                        "SID profiles (*.xml)", patterns,
                                        profile_last_dir, on_import_file, button);
    gtk_widget_show(dialog);
}

/** \brief  The current settings as a profile (name etc. not set) */
static sid_profile_file_t *profile_from_current(void)
{
    sid_profile_file_t *p = g_new0(sid_profile_file_t, 1);
    GString *v = g_string_new(NULL);
    int i;

    /* every setting, defaults included: the file doesn't depend on them */
    for (i = 0; profile_resources[i] != NULL; i++) {
        int value;

        if (resources_query_type(profile_resources[i]) == RES_INTEGER
                && resources_get_int(profile_resources[i], &value) == 0) {
            g_string_append_printf(v, "%s%s=%d", v->len ? ";" : "", profile_resources[i], value);
        }
    }
    p->values = g_string_free(v, FALSE);
    p->level = SID_PROFILE_LEVEL;
    p->release = g_strdup(SID_PROFILE_RELEASE);
    return p;
}

/** \brief  Save dialog closed: write the profile */
static void on_export_file(GtkDialog *dialog, gchar *filename, gpointer data)
{
    sid_profile_file_t *p = data;
    GtkWindow *parent = gtk_window_get_transient_for(GTK_WINDOW(dialog));

    /* close the chooser first: an error dialog over it can hang the UI on
     * Windows (VICE bug #2205) */
    gtk_widget_destroy(GTK_WIDGET(dialog));
    if (filename != NULL) {
        char *path = g_str_has_suffix(filename, ".xml") || g_str_has_suffix(filename, ".XML")
                     ? g_strdup(filename) : g_strconcat(filename, ".xml", NULL);
        char *xml = sid_profile_file_to_xml(p);
        char *error = NULL;
        sid_profile_file_t *back = sid_profile_file_parse(xml, strlen(xml), profile_resources,
                                                          SID_PROFILE_LEVEL, &error);
        GError *err = NULL;

        profile_last_dir_update(path);
        /* what we write must read back as the same settings */
        if (back == NULL || strcmp(back->values, p->values) != 0) {
            vice_gtk3_message_error(parent, "Export SID profile",
                                    "Cannot export: %s.", error != NULL ? error : "check failed");
        } else if (!g_file_set_contents(path, xml, -1, &err)) {
            vice_gtk3_message_error(parent, "Export SID profile",
                                    "Cannot write %s: %s", path, err->message);
            g_error_free(err);
        } else {
            log_message(LOG_DEFAULT, "SID profile \"%s\" exported to %s", p->name, path);
        }
        sid_profile_file_free(back);
        g_free(error);
        g_free(xml);
        g_free(path);
        g_free(filename);
    }
    sid_profile_file_free(p);
}

/** \brief  Labelled entry in a grid row */
static GtkWidget *add_entry_row(GtkWidget *grid, int row, const char *label,
                                const char *text, int max)
{
    GtkWidget *l = gtk_label_new(label);
    GtkWidget *e = gtk_entry_new();

    gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
    gtk_entry_set_max_length(GTK_ENTRY(e), max);
    gtk_entry_set_text(GTK_ENTRY(e), text != NULL ? text : "");
    gtk_entry_set_width_chars(GTK_ENTRY(e), 40);
    gtk_widget_set_hexpand(e, TRUE);
    gtk_entry_set_activates_default(GTK_ENTRY(e), TRUE);
    gtk_grid_attach(GTK_GRID(grid), l, 0, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), e, 1, row, 1, 1);
    return e;
}

static gboolean values_lookup(const char *data, const char *name, int *value);

/** \brief  Own profile name of an extra SID, or NULL ("Same as SID #1") */
static const char *extra_profile_name(int chipno)
{
    const char *name = NULL;

    if (chipno > 0) {
        resources_get_string_sprintf("Sid%dProfile", &name, chipno + 1);
    }
    return (name != NULL && *name != '\0') ? name : NULL;
}

/** \brief  Settings of a SID to export: its own, or SID #1's (g_free()) */
static char *export_values(int chipno)
{
    const char *data = NULL;

    if (extra_profile_name(chipno) != NULL) {
        resources_get_string_sprintf("Sid%dProfileData", &data, chipno + 1);
        if (data != NULL) {
            return sid_profile_full_values(data);
        }
    }
    return sid_profile_full_values(NULL);
}

/** \brief  The listed profile whose values a SID still has, or NULL */
static const profile_entry_t *export_source(int chipno, const char *values)
{
    const char *own = extra_profile_name(chipno);
    const profile_entry_t *e;
    int idx;
    int i;

    chip_profile_recall();
    idx = profile_find(own != NULL ? own : chip_profile_selected);
    if (idx < 0) {
        return NULL;
    }
    e = g_ptr_array_index(profile_list, idx);
    for (i = 0; profile_resources[i] != NULL; i++) {
        int want;
        int have;

        if (values_lookup(e->values, profile_resources[i], &want)
                && (!values_lookup(values, profile_resources[i], &have) || have != want)) {
            return NULL;
        }
    }
    return e;
}

/** \brief  Fields of the export dialog */
typedef struct export_dialog_s {
    GtkWidget *name_e;  /**< name entry */
    GtkWidget *chip_e;  /**< chip markings entry */
    GtkWidget *desc_e;  /**< description entry */
} export_dialog_t;

/** \brief  Chosen SID of the export dialog (chip number, 0 = SID #1) */
static int export_chosen(GtkWidget *sid_combo)
{
    const char *id = gtk_combo_box_get_active_id(GTK_COMBO_BOX(sid_combo));

    return id != NULL ? atoi(id) : 0;
}

/** \brief  Export dialog: another SID chosen, its texts in the fields */
static void on_export_sid_changed(GtkWidget *sid_combo, gpointer data)
{
    export_dialog_t *d = data;
    int chipno = export_chosen(sid_combo);
    char *values = export_values(chipno);
    const profile_entry_t *src = export_source(chipno, values);
    const char *name = src != NULL ? src->name : extra_profile_name(chipno);

    gtk_entry_set_text(GTK_ENTRY(d->name_e), name != NULL ? name : "My 6581 profile");
    gtk_entry_set_text(GTK_ENTRY(d->chip_e),
                       src != NULL && src->chip != NULL ? src->chip : "");
    gtk_entry_set_text(GTK_ENTRY(d->desc_e),
                       src != NULL && src->description != NULL ? src->description : "");
    g_free(values);
}

/** \brief  List of the SIDs that can be exported: SID #1, and the extra SIDs
 *          in use that are reSIDfp 6581s
 */
static GtkWidget *export_sid_combo_create(void)
{
    GtkWidget *combo = gtk_combo_box_text_new();
    int engine = 0;
    int extras = 0;
    int n;

    resources_get_int("SidEngine", &engine);
    resources_get_int("SidStereo", &extras);
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo), "0", "SID #1 ($D400)");
    for (n = 1; n <= extras && n < SOUND_SIDS_MAX; n++) {
        const char *own = extra_profile_name(n);
        int address = 0;
        char id[8];
        char *text;

        if (engine != SID_ENGINE_RESIDFP || sid_get_chip_model(n) != SID_MODEL_6581) {
            continue;
        }
        resources_get_int_sprintf("Sid%dAddressStart", &address, n + 1);
        g_snprintf(id, sizeof id, "%d", n);
        if (own != NULL) {
            text = g_strdup_printf("SID #%d ($%04X): %s", n + 1, (unsigned int)address, own);
        } else {
            text = g_strdup_printf("SID #%d ($%04X): same as SID #1", n + 1,
                                   (unsigned int)address);
        }
        gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(combo), id, text);
        g_free(text);
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(combo), 0);
    gtk_widget_set_tooltip_text(combo,
            "Whose 6581 filter settings go into the file: SID #1's, or an extra"
            " SID's own settings");
    return combo;
}

/** \brief  "Export..." button: choose a SID, name its settings, save them */
static void on_export_clicked(GtkWidget *button, gpointer data)
{
    GtkWindow *parent = parent_of(button);
    sid_profile_file_t *p = profile_from_current();
    export_dialog_t d;
    GtkWidget *dialog;
    GtkWidget *grid;
    GtkWidget *sid_combo;
    GtkWidget *name_e;
    GtkWidget *chip_e;
    GtkWidget *desc_e;
    GtkWidget *save;
    char *fname;

    dialog = gtk_dialog_new_with_buttons("Export SID profile", parent,
                                         GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
                                         "Cancel", GTK_RESPONSE_CANCEL,
                                         "Save...", GTK_RESPONSE_ACCEPT,
                                         NULL);
    grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
    gtk_container_set_border_width(GTK_CONTAINER(grid), 12);
    {
        GtkWidget *note = gtk_label_new(
                "Saves the reSIDfp 6581 filter settings of a SID as a profile file that\n"
                "others can import (vice-grue, or vice-gsync " SID_PROFILE_RELEASE " or newer).");

        gtk_label_set_xalign(GTK_LABEL(note), 0.0f);
        gtk_grid_attach(GTK_GRID(grid), note, 0, 0, 2, 1);
    }
    {
        GtkWidget *l = gtk_label_new("SID");

        gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
        sid_combo = export_sid_combo_create();
        gtk_grid_attach(GTK_GRID(grid), l, 0, 1, 1, 1);
        gtk_grid_attach(GTK_GRID(grid), sid_combo, 1, 1, 1, 1);
    }
    name_e = add_entry_row(grid, 2, "Name", NULL, SID_PROFILE_MAX_NAME);
    chip_e = add_entry_row(grid, 3, "Chip (markings)", NULL, 200);
    desc_e = add_entry_row(grid, 4, "Description", NULL, 2000);
    d.name_e = name_e;
    d.chip_e = chip_e;
    d.desc_e = desc_e;
    /* start from the profile's texts if the SID's settings are still its own */
    on_export_sid_changed(sid_combo, &d);
    g_signal_connect(G_OBJECT(sid_combo), "changed", G_CALLBACK(on_export_sid_changed), &d);
    gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dialog))), grid,
                       TRUE, TRUE, 0);
    gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_ACCEPT);
    gtk_widget_show_all(dialog);

    for (;;) {
        if (gtk_dialog_run(GTK_DIALOG(dialog)) != GTK_RESPONSE_ACCEPT) {
            gtk_widget_destroy(dialog);
            sid_profile_file_free(p);
            return;
        }
        g_free(p->name);
        p->name = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(name_e))));
        if (p->name[0] != '\0') {
            break;
        }
        gtk_widget_grab_focus(name_e);      /* a profile needs a name */
    }
    p->chip = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(chip_e))));
    p->description = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(desc_e))));
    g_free(p->values);
    p->values = export_values(export_chosen(sid_combo));
    gtk_widget_destroy(dialog);

    fname = profile_file_name(p->name);
    save = vice_gtk3_save_file_dialog("Export SID profile", fname, TRUE, profile_last_dir,
                                      on_export_file, p);
    g_free(fname);
    gtk_widget_show(save);
}

/** \brief  Create the 6581 chip profile list with its Import/Export buttons
 *
 * \param[in]   on_applied  called after a profile was set (may be NULL), so
 *                          the host can show the new values on its sliders
 */
/** \brief  Value of a setting in "Resource=value;..." (FALSE: not there) */
static gboolean values_lookup(const char *data, const char *name, int *value)
{
    size_t len = strlen(name);
    const char *c = data;

    while (c != NULL && *c != '\0') {
        if (strncmp(c, name, len) == 0 && c[len] == '=') {
            *value = atoi(c + len + 1);
            return TRUE;
        }
        c = strchr(c, ';');
        if (c != NULL) {
            c++;
        }
    }
    return FALSE;
}

char *sid_profile_full_values(const char *data)
{
    GString *v = g_string_new(NULL);
    int i;

    for (i = 0; profile_resources[i] != NULL; i++) {
        int value = 0;

        if (resources_query_type(profile_resources[i]) != RES_INTEGER) {
            continue;
        }
        if (data == NULL) {
            resources_get_int(profile_resources[i], &value);
        } else if (!values_lookup(data, profile_resources[i], &value)) {
            sid_residfp_profile_base(profile_resources[i], &value);
        }
        g_string_append_printf(v, "%s%s=%d", v->len ? ";" : "", profile_resources[i], value);
    }
    return g_string_free(v, FALSE);
}

gboolean sid_profile_is_listed(const char *name)
{
    profiles_rebuild();
    return name != NULL && *name != '\0' && profile_find(name) >= 0;
}

char *sid_profile_save_values(GtkWidget *from, const char *values, const char *suggested)
{
    GtkWindow *parent = parent_of(from);
    GtkWidget *dialog;
    GtkWidget *grid;
    GtkWidget *name_e;
    GtkWidget *chip_e;
    GtkWidget *desc_e;
    sid_profile_file_t *p;
    char *name = NULL;
    char *dir;
    char *dest = NULL;
    char *xml;
    int idx;
    GError *err = NULL;

    profiles_rebuild();
    dialog = gtk_dialog_new_with_buttons("Save as profile", parent,
                                         GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
                                         "Cancel", GTK_RESPONSE_CANCEL,
                                         "Save", GTK_RESPONSE_ACCEPT,
                                         NULL);
    grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
    gtk_container_set_border_width(GTK_CONTAINER(grid), 12);
    {
        GtkWidget *note = gtk_label_new(
                "Keeps these settings as a profile: it is in every SID's profile list\n"
                "from now on, and Export... can save it for others.");

        gtk_label_set_xalign(GTK_LABEL(note), 0.0f);
        gtk_grid_attach(GTK_GRID(grid), note, 0, 0, 2, 1);
    }
    name_e = add_entry_row(grid, 1, "Name", suggested, SID_PROFILE_MAX_NAME);
    chip_e = add_entry_row(grid, 2, "Chip (markings)", NULL, 200);
    desc_e = add_entry_row(grid, 3, "Description", NULL, 2000);
    gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dialog))), grid,
                       TRUE, TRUE, 0);
    gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_ACCEPT);
    gtk_widget_show_all(dialog);

    for (;;) {
        if (gtk_dialog_run(GTK_DIALOG(dialog)) != GTK_RESPONSE_ACCEPT) {
            gtk_widget_destroy(dialog);
            return NULL;
        }
        g_free(name);
        name = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(name_e))));
        if (name[0] == '\0') {
            gtk_widget_grab_focus(name_e);
            continue;
        }
        idx = profile_find(name);
        if (idx < 0) {
            break;
        }
        if (((profile_entry_t *)g_ptr_array_index(profile_list, idx))->path == NULL) {
            vice_gtk3_message_error(GTK_WINDOW(dialog), "Save as profile",
                                    "\"%s\" is a built-in profile: choose another name.", name);
            gtk_widget_grab_focus(name_e);
            continue;
        }
        {
            GtkWidget *ask = gtk_message_dialog_new(GTK_WINDOW(dialog),
                    GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
                    GTK_MESSAGE_QUESTION, GTK_BUTTONS_YES_NO,
                    "A profile called \"%s\" is there already. Replace it?", name);
            int r = gtk_dialog_run(GTK_DIALOG(ask));

            gtk_widget_destroy(ask);
            if (r == GTK_RESPONSE_YES) {
                dest = g_strdup(((profile_entry_t *)g_ptr_array_index(profile_list, idx))->path);
                break;
            }
            gtk_widget_grab_focus(name_e);
        }
    }

    p = g_new0(sid_profile_file_t, 1);
    p->name = g_strdup(name);
    p->values = g_strdup(values);
    p->chip = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(chip_e))));
    p->description = g_strstrip(g_strdup(gtk_entry_get_text(GTK_ENTRY(desc_e))));
    p->level = SID_PROFILE_LEVEL;
    p->release = g_strdup(SID_PROFILE_RELEASE);
    gtk_widget_destroy(dialog);

    dir = profile_dir();
    g_mkdir_with_parents(dir, 0755);
    if (dest == NULL) {
        char *fname = profile_file_name(name);
        int n;

        dest = g_build_filename(dir, fname, NULL);
        for (n = 2; g_file_test(dest, G_FILE_TEST_EXISTS) && n < 1000; n++) {
            char *alt = g_strdup_printf("%.*s-%d.xml", (int)strlen(fname) - 4, fname, n);

            g_free(dest);
            dest = g_build_filename(dir, alt, NULL);
            g_free(alt);
        }
        g_free(fname);
    }
    xml = sid_profile_file_to_xml(p);
    if (!g_file_set_contents(dest, xml, -1, &err)) {
        vice_gtk3_message_error(parent, "Save as profile",
                                "Cannot write %s: %s", dest, err->message);
        g_error_free(err);
        g_free(name);
        name = NULL;
    } else {
        log_message(LOG_DEFAULT, "SID profile \"%s\" saved to %s", name, dest);
    }
    profiles_rebuild();
    g_free(xml);
    g_free(dest);
    g_free(dir);
    sid_profile_file_free(p);
    return name;
}

/** \brief  Extra SID profile list (changed): set Sid<n>ProfileData, then
 *          Sid<n>Profile (the SID is set up again with them)
 */
static void on_extra_profile_changed(GtkComboBox *self, gpointer data)
{
    int chipno = GPOINTER_TO_INT(data);
    GtkTreeIter iter;
    gchar *name = NULL;
    int index;

    if (!gtk_combo_box_get_active_iter(self, &iter)) {
        return;
    }
    sid_profile_editor_close(chipno);
    gtk_tree_model_get(gtk_combo_box_get_model(self), &iter, 0, &name, -1);
    if (name == NULL || *name == '\0') {
        resources_set_string_sprintf("Sid%dProfile", "", chipno + 1);
    } else {
        index = profile_find(name);
        if (index >= 0) {
            profile_entry_t *e = g_ptr_array_index(profile_list, index);

            resources_set_string_sprintf("Sid%dProfileData", e->values, chipno + 1);
        }
        /* a missing one keeps the values it was set with */
        resources_set_string_sprintf("Sid%dProfile", name, chipno + 1);
    }
    g_free(name);
}

/** \brief  Create the chip profile list of an extra SID
 *
 * "Same as SID #1" first, then every built-in and imported profile. A profile
 * set earlier that is no longer in the list (a deleted import) is shown as
 * missing and keeps its values; a built-in or imported one gets its current
 * values (a newer VICE may have refitted it).
 *
 * \param[in]   chipno  number of the SID, 1 for SID #2
 *
 * \return  GtkComboBox
 */
GtkWidget *sid_extra_profile_combo_create(int chipno)
{
    GtkWidget       *combo;
    GtkCellRenderer *renderer;
    GtkListStore    *model;
    GtkTreeIter      iter;
    const char      *current = NULL;
    int              active = 0;
    int              row = 1;
    guint            i;

    profiles_rebuild();
    resources_get_string_sprintf("Sid%dProfile", &current, chipno + 1);

    model = gtk_list_store_new(2, G_TYPE_STRING, G_TYPE_STRING);
    gtk_list_store_append(model, &iter);
    gtk_list_store_set(model, &iter, 0, "", 1, "Same as SID #1", -1);
    for (i = 0; i < profile_list->len; i++, row++) {
        profile_entry_t *e = g_ptr_array_index(profile_list, i);
        char *shown = (e->path != NULL) ? g_strdup_printf("%s (imported)", e->name)
                                        : g_strdup(e->name);

        gtk_list_store_append(model, &iter);
        gtk_list_store_set(model, &iter, 0, e->name, 1, shown, -1);
        g_free(shown);
        if (current != NULL && strcmp(e->name, current) == 0) {
            const char *data = NULL;

            active = row;
            resources_get_string_sprintf("Sid%dProfileData", &data, chipno + 1);
            if (data == NULL || strcmp(data, e->values) != 0) {
                resources_set_string_sprintf("Sid%dProfileData", e->values, chipno + 1);
            }
        }
    }
    if (current != NULL && *current != '\0' && active == 0) {
        char *shown = g_strdup_printf("%s (own settings)", current);

        gtk_list_store_append(model, &iter);
        gtk_list_store_set(model, &iter, 0, current, 1, shown, -1);
        g_free(shown);
        active = row;
    }

    combo = gtk_combo_box_new_with_model(GTK_TREE_MODEL(model));
    g_object_unref(model);
    renderer = gtk_cell_renderer_text_new();
    gtk_cell_layout_pack_start(GTK_CELL_LAYOUT(combo), renderer, TRUE);
    gtk_cell_layout_set_attributes(GTK_CELL_LAYOUT(combo), renderer, "text", 1, NULL);
    gtk_combo_box_set_active(GTK_COMBO_BOX(combo), active);
    gtk_widget_set_tooltip_text(combo,
            "Filter settings of this SID (reSIDfp 6581). \"Same as SID #1\": the "
            "settings of the first SID and its sliders. A profile: this SID's own, "
            "the sliders don't change it; Edit... gives it sliders of its own. "
            "Import profile... below the list adds profile files.");
    g_signal_connect(G_OBJECT(combo), "changed", G_CALLBACK(on_extra_profile_changed),
                     GINT_TO_POINTER(chipno));
    return combo;
}

GtkWidget *sid_chip_profile_combo_create(void (*on_applied)(void))
{
    GtkWidget       *combo;
    GtkCellRenderer *renderer;
    int              sel;
    gulong           handler;

    profiles_rebuild();

    combo    = gtk_combo_box_new();
    renderer = gtk_cell_renderer_text_new();
    gtk_cell_layout_pack_start(GTK_CELL_LAYOUT(combo), renderer, TRUE);
    gtk_cell_layout_set_attributes(GTK_CELL_LAYOUT(combo), renderer, "text", 1, NULL);
    gtk_widget_set_hexpand(combo, TRUE);
    g_object_set_data(G_OBJECT(combo), "on-applied", (gpointer)on_applied);

    /* show the last selected profile if the sliders were not changed since */
    chip_profile_recall();
    sel = profile_find(chip_profile_selected);
    if (sel >= 0 && !chip_profile_matches(((profile_entry_t *)g_ptr_array_index(profile_list, sel))->values)) {
        sel = -1;
    }
    chip_profile_combo_fill(combo, sel >= 0 ? chip_profile_selected : NULL);
    chip_profile_set_tooltip(combo, sel >= 0 ? g_ptr_array_index(profile_list, sel) : NULL);
    handler = g_signal_connect(G_OBJECT(combo),
                               "changed",
                               G_CALLBACK(on_chip_profile_changed),
                               NULL);
    g_object_set_data(G_OBJECT(combo), "handler", GSIZE_TO_POINTER(handler));

    chip_combos = g_slist_prepend(chip_combos, combo);
    g_signal_connect_unlocked(G_OBJECT(combo), "destroy", G_CALLBACK(on_chip_combo_destroy), NULL);
    gtk_widget_show(combo);
    return combo;
}

/* ---- 8580 chip profiles (15 Dec 2026) ----
 *
 * The 8580 settings are shared by every 8580 (one filter model config), so a
 * profile sets them for all 8580 SIDs. Its own resource list: choosing a 6581
 * profile never changes them, and an 8580 profile never changes the 6581's.
 * Fitted with vice/out/fitwork/filtertest/sid8580 (lpbp8580, res8580, lab
 * program 48, score8580 on the tunes); see FORK-CHANGES "8580 chip profiles".
 */

/** \brief  Resources an 8580 chip profile sets */
static const char * const profile_resources_8580[] = {
    "SidResid8580FilterCurve", "SidResid8580Resonance",
    "SidResid8580SwitchDC", "SidResid8580SampleLevel",
    NULL
};

/** \brief  8580 chip profiles (name, values, tooltip) */
static const struct {
    const char *name;
    const char *values;
    const char *tip;
} chip_profiles_8580[] = {
#include "../../../lib/libresidfp/src/chip_profiles_8580.inc"
};

/** \brief  Whether the 8580 resources are those of profile values */
static gboolean profile8580_matches(const char *values)
{
    int i;
    int value;
    int current;

    for (i = 0; profile_resources_8580[i] != NULL; i++) {
        if (chip_profile_value(values, profile_resources_8580[i], &value) == 0
                && resources_get_int(profile_resources_8580[i], &current) == 0
                && current != value) {
            return FALSE;
        }
    }
    return TRUE;
}

/** \brief  Tooltip of the 8580 list: the profile's, and that all 8580s share it */
static void profile8580_set_tooltip(GtkWidget *combo, int sel)
{
    char *text = g_strdup_printf("%s\n\nAll 8580 SIDs share these settings.",
                                 sel >= 0 ? chip_profiles_8580[sel].tip
                                 : "Your own 8580 settings (no profile has these values)");

    gtk_widget_set_tooltip_text(combo, text);
    g_free(text);
}

/** \brief  Select the profile the 8580 resources match (none: no selection) */
void sid_chip_profile_8580_combo_sync(GtkWidget *combo)
{
    gulong handler = GPOINTER_TO_SIZE(g_object_get_data(G_OBJECT(combo), "handler"));
    int sel = -1;
    int i;

    for (i = 0; i < (int)G_N_ELEMENTS(chip_profiles_8580); i++) {
        if (profile8580_matches(chip_profiles_8580[i].values)) {
            sel = i;
            break;
        }
    }
    g_signal_handler_block(combo, handler);
    gtk_combo_box_set_active(GTK_COMBO_BOX(combo), sel);
    g_signal_handler_unblock(combo, handler);
    profile8580_set_tooltip(combo, sel);
}

static void on_profile8580_changed(GtkComboBox *combo, gpointer data)
{
    void (*on_applied)(void) = g_object_get_data(G_OBJECT(combo), "on-applied");
    int sel = gtk_combo_box_get_active(combo);
    int i;
    int value;

    if (sel < 0) {
        return;
    }
    for (i = 0; profile_resources_8580[i] != NULL; i++) {
        if (chip_profile_value(chip_profiles_8580[sel].values, profile_resources_8580[i], &value) == 0) {
            resources_set_int(profile_resources_8580[i], value);
        }
    }
    profile8580_set_tooltip(GTK_WIDGET(combo), sel);
    if (on_applied != NULL) {
        on_applied();
    }
}

/** \brief  Re-select when the list opens (the sliders may have moved) */
static void on_profile8580_popup(GObject *combo, GParamSpec *pspec, gpointer data)
{
    gboolean shown = FALSE;

    g_object_get(combo, "popup-shown", &shown, NULL);
    if (shown) {
        sid_chip_profile_8580_combo_sync(GTK_WIDGET(combo));
    }
}

GtkWidget *sid_chip_profile_8580_combo_create(void (*on_applied)(void))
{
    GtkWidget *combo = gtk_combo_box_text_new();
    gulong handler;
    int i;

    for (i = 0; i < (int)G_N_ELEMENTS(chip_profiles_8580); i++) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), chip_profiles_8580[i].name);
    }
    gtk_widget_set_hexpand(combo, TRUE);
    g_object_set_data(G_OBJECT(combo), "on-applied", (gpointer)on_applied);
    handler = g_signal_connect(G_OBJECT(combo), "changed", G_CALLBACK(on_profile8580_changed), NULL);
    g_object_set_data(G_OBJECT(combo), "handler", GSIZE_TO_POINTER(handler));
    g_signal_connect(G_OBJECT(combo), "notify::popup-shown", G_CALLBACK(on_profile8580_popup), NULL);
    sid_chip_profile_8580_combo_sync(combo);
    gtk_widget_show(combo);
    return combo;
}

GtkWidget *sid_profile_io_buttons_create(void (*on_applied)(void))
{
    GtkWidget *box;
    GtkWidget *button;

    box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);

    button = gtk_button_new_with_label("Import profile...");
    gtk_widget_set_tooltip_text(button,
            "Add a SID chip profile file (.xml), e.g. a newly published one, to "
            "every SID's list, and use it on SID #1. It is checked against this "
            "VICE first: a profile made for a newer VICE is refused, and nothing "
            "changes. If the name is taken, you can replace that profile or give "
            "the new one another name.");
    g_object_set_data(G_OBJECT(button), "on-applied", (gpointer)on_applied);
    g_signal_connect(button, "clicked", G_CALLBACK(on_import_clicked), NULL);
    gtk_box_pack_start(GTK_BOX(box), button, FALSE, FALSE, 0);

    button = gtk_button_new_with_label("Export profile...");
    gtk_widget_set_tooltip_text(button,
            "Save the 6581 filter settings of SID #1 or of an extra SID as a "
            "profile file (.xml) to share; others import it with Import profile...");
    g_signal_connect(button, "clicked", G_CALLBACK(on_export_clicked), NULL);
    gtk_box_pack_start(GTK_BOX(box), button, FALSE, FALSE, 0);
    gtk_widget_show_all(box);
    return box;
}

#endif
