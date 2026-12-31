/** \file   lastdir.c
 * \brief   Last directory used wrapper code
 *
 * Simple code to handle last used directories for file dialogs.
 *
 * Since Gtk3 refuses to remember the last used directory and the last used file
 * for a file dialog (or even present a shitty 'last used files' list), we need
 * something to remember the last used directory and last used file on a
 * per-dialog basis.
 *
 * This code will handle that, with a very little extra code. Currently this
 * only works with GtkFileChooser-derived widgets, but that's basically all we
 * use in Gtk3-VICE at the moment.
 *
 * The basic API is this:
 *
 * In the code using this API, declare static `gchar *` variables to hold the
 * last used directory and last used file.
 *
 * For example:
 * \code{.c}
 *  static gchar *last_dir = NULL;
 *  static gchar *last_file = NULL;
 * \endcode
 *
 * In the dialog building code, add a call to lastdir_set():
 * \code{.c}
 *  lastdir_set(dialog, &last_dir, &last_file);
 * \endcode
 *
 * Whenever the last directory needs to be updated, for example when the user
 * has selected a file, add a call to lastdir_update():
 * \code{.c}
 *  lastdir_update(dialog, &last_dir, &last_file);
 * \endcode
 *
 * And finally when shutting down the dialog/UI, don't forget to call
 * \code{.c}
 * lastdir_shutdown(&last_dir, &last_file);
 * \endcode
 * to clean up the resources used.
 *
 * Both `last_dir` and `last_file` are allowed to be `NULL`, in which case
 * the code ignores the directory or filename components of a dialog.
 *
 * Maybe just look at src/arch/gtk3/uidiskattach.c to get an idea.
 *
 * \author  Bas Wassink <b.wassink@ziggo.nl>
 *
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

#include <stdio.h>
#include <string.h>
#include <gtk/gtk.h>

#include "archdep.h"
#include "lib.h"
#include "log.h"
#include "machine.h"
#include "resources.h"
#include "util.h"
#include "vice_gtk3.h"

#include "lastdir.h"


/** \brief  Folder of the file selected in a dialog
 *
 * A file picked from GTK's "Recent" list or its search has no "current
 * folder", so look at the file first.
 *
 * \param[in]   widget  GtkFileChooser widget
 *
 * \return  folder or `NULL`, free with g_free()
 */
static gchar *chooser_dir(GtkWidget *widget)
{
    gchar *file = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(widget));
    gchar *dir;

    if (file == NULL) {
        return gtk_file_chooser_get_current_folder(GTK_FILE_CHOOSER(widget));
    }
    dir = g_path_get_dirname(file);
    g_free(file);
    return dir;
}

/** \brief  Set directory of the GtkFileChooser \a widget using *\a last
 *
 * \param[in,out]   widget      GtkFileChooser widget
 * \param[in]       last_dir    pointer to last directory string pointer
 * \param[in]       last_file   pointer to last file selected in directory
 */
void lastdir_set(GtkWidget *widget, gchar **last_dir, gchar **last_file)
{
    if (last_dir != NULL && *last_dir != NULL) {
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(widget), *last_dir);
    }
    if (last_file != NULL && *last_file != NULL) {
        gtk_file_chooser_set_filename(GTK_FILE_CHOOSER(widget), *last_file);
    }
}


/** \brief  Update the last used directory and/or filename
 *
 * Updates *\a last to the directory currently used by \a widget
 *
 * \param[in]   widget      GtkFileChooser widget
 * \param[out]  last_dir    pointer to string pointer containing the last used dir
 * \param[out]  last_file   pointer to string pointer containing the last used file
 */
void lastdir_update(GtkWidget *widget, gchar **last_dir, gchar **last_file)
{
    gchar *new_dir;
    gchar *new_file;

    if (last_dir != NULL) {
        new_dir = chooser_dir(widget);
        if (new_dir != NULL) {
            /* clean up previous value */
            if (*last_dir != NULL) {
                g_free(*last_dir);
            }
            *last_dir = new_dir;
        }
    }

    if (last_file != NULL) {
        new_file = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(widget));
        if (new_file != NULL) {
            if (*last_file != NULL) {
                g_free(*last_file);
            }
            *last_file = new_file;
        }
    }
}


/** \brief  Update last used directory and/or filename
 *
 * Store new values for dir and filename freeing the old data.
 *
 * If `NULL` is passed the related object will only be freed and set to `NULL`.
 *
 * \param[in]   dirname     new directory
 * \param[in]   last_dir    object to copy \a dirname to
 * \param[in]   filename    new filename
 * \param[in]   last_file   object to copy \a filename to
 */
void lastdir_update_raw(char *dirname, char **last_dir,
                        char *filename, char **last_file)
{
    if (last_dir != NULL) {
        if (*last_dir != NULL) {
            g_free(*last_dir);
            *last_dir = NULL;
        }
        if (dirname != NULL) {
            *last_dir = g_strdup(dirname);
        }
    }

    if (last_file != NULL) {
        if (*last_file != NULL) {
            g_free(*last_file);
            *last_file = NULL;
        }
        if (filename != NULL) {
            *last_file = g_strdup(filename);
        }
    }
}


/** \brief  Free memory used by *\a last_dir and \a last_file
 *
 * Clean up memory used by last used directory and filename.
 *
 * \param[in]   last_dir    location of last used directory
 * \param[in]   last_file   location of last used filename
 */
void lastdir_shutdown(gchar **last_dir, gchar **last_file)
{
    if (last_dir != NULL) {
        if (*last_dir != NULL) {
            g_free(*last_dir);
            *last_dir = NULL;
        }
    }
    if (last_file != NULL) {
        if (*last_file != NULL) {
            g_free(*last_file);
            *last_file = NULL;
        }
    }
}


/*
 * The last used folders of the image and SID dialogs. The dialogs of a group
 * share a folder, and it is written to a file of its own, so the next start of
 * the emulator goes on from there even when the settings aren't saved.
 *
 * With the resource "MediaStartDir" set every start begins in that folder.
 */

/** \brief  Names of the groups in the file */
static const char * const group_names[LASTDIR_GROUPS] = { "Media", "SID" };

/** \brief  Last used folder of each group, `NULL` when not known (yet) */
static gchar *group_dir[LASTDIR_GROUPS];

/** \brief  Start folder each group has begun with */
static gchar *group_start[LASTDIR_GROUPS];

/** \brief  Was the folder of the group read from the file? */
static gboolean group_read[LASTDIR_GROUPS];


/** \brief  Path of the file with the last used folders (lib_free() it) */
static char *groups_path(void)
{
    return util_join_paths(archdep_user_config_path(), "last-folders.txt", NULL);
}


/** \brief  Read the file with the last used folders
 *
 * \param[in]   path    path of the file
 *
 * \return  key file, empty when there is no file yet (g_key_file_free() it)
 */
static GKeyFile *groups_load(const char *path)
{
    GKeyFile *keys = g_key_file_new();

    g_key_file_load_from_file(keys, path, G_KEY_FILE_KEEP_COMMENTS, NULL);
    return keys;
}


/** \brief  Get the folder of a group from the last run of this emulator
 *
 * \param[in]   group   dialog group
 *
 * \return  folder or `NULL`, free with g_free()
 */
static gchar *group_load(lastdir_group_t group)
{
    char *path = groups_path();
    GKeyFile *keys = groups_load(path);
    /* stored as URI: a filename doesn't have to be valid UTF-8 */
    gchar *uri = g_key_file_get_string(keys, machine_name, group_names[group], NULL);
    gchar *dir = uri != NULL ? g_filename_from_uri(uri, NULL, NULL) : NULL;

    g_free(uri);
    g_key_file_free(keys);
    lib_free(path);
    return dir;
}


/** \brief  Keep the folder of a group for the next run of this emulator
 *
 * \param[in]   group   dialog group
 */
static void group_save(lastdir_group_t group)
{
    gchar *uri = g_filename_to_uri(group_dir[group], NULL, NULL);
    GError *error = NULL;
    GKeyFile *keys;
    char *path;

    if (uri == NULL) {
        return;
    }
    path = groups_path();
    /* read it again: another emulator may have changed its own part */
    keys = groups_load(path);
    g_key_file_set_string(keys, machine_name, group_names[group], uri);
    if (!g_key_file_save_to_file(keys, path, &error)) {
        log_warning(LOG_DEFAULT, "Cannot write the last used folders to %s: %s",
                    path, error->message);
        g_error_free(error);
    }
    g_key_file_free(keys);
    lib_free(path);
    g_free(uri);
}


/** \brief  Set the folder of a group
 *
 * \param[in]   group   dialog group
 * \param[in]   dir     folder (copied)
 */
static void group_set(lastdir_group_t group, const gchar *dir)
{
    if (g_strcmp0(group_dir[group], dir) != 0) {
        g_free(group_dir[group]);
        group_dir[group] = g_strdup(dir);
    }
    group_read[group] = TRUE;
}


/** \brief  Handler for the 'key-press-event' event of a dialog: Alt+Home
 *
 * GTK's key for the user's home folder goes to the start folder.
 *
 * \param[in]   widget  GtkFileChooser widget
 * \param[in]   event   key event
 * \param[in]   data    start folder
 *
 * \return  TRUE when handled
 */
static gboolean on_key_press(GtkWidget *widget, GdkEventKey *event, gpointer data)
{
    if ((event->state & gtk_accelerator_get_default_mod_mask()) == GDK_MOD1_MASK
            && (event->keyval == GDK_KEY_Home || event->keyval == GDK_KEY_KP_Home)) {
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(widget), data);
        return TRUE;
    }
    return FALSE;
}


/** \brief  Free the start folder of a dialog's key handler */
static void free_start_dir(gpointer data, GClosure *closure)
{
    g_free(data);
}


/** \brief  Let a dialog begin in the folder of its group
 *
 * That is the start folder ("MediaStartDir") for the first dialog after the
 * start of the emulator or after a change of the setting, otherwise the last
 * used folder. The start folder is also put in the list on the left.
 *
 * \param[in,out]   widget      GtkFileChooser widget
 * \param[in]       group       dialog group
 * \param[in]       last_file   last file selected in this dialog, or `NULL`
 *
 * \return  FALSE if there is no folder to begin in
 */
gboolean lastdir_open(GtkWidget *widget, lastdir_group_t group, gchar **last_file)
{
    GtkFileChooser *chooser = GTK_FILE_CHOOSER(widget);
    const char *start = NULL;
    gboolean ok = FALSE;

    resources_get_string("MediaStartDir", &start);
    if (start != NULL && *start != '\0' && g_file_test(start, G_FILE_TEST_IS_DIR)) {
        if (g_strcmp0(start, group_start[group]) != 0) {
            g_free(group_start[group]);
            group_start[group] = g_strdup(start);
            group_set(group, start);
        }
        gtk_file_chooser_add_shortcut_folder(chooser, start, NULL);
        g_signal_connect_data(widget, "key-press-event", G_CALLBACK(on_key_press),
                              g_strdup(start), free_start_dir, 0);
    }

    if (!group_read[group]) {
        gchar *dir = group_load(group);

        group_set(group, dir);
        g_free(dir);
    }

    if (group_dir[group] != NULL && g_file_test(group_dir[group], G_FILE_TEST_IS_DIR)) {
        ok = gtk_file_chooser_set_current_folder(chooser, group_dir[group]);

        /* select the last file if it is in that folder */
        if (last_file != NULL && *last_file != NULL) {
            gchar *dir = g_path_get_dirname(*last_file);

            if (strcmp(dir, group_dir[group]) == 0) {
                gtk_file_chooser_set_filename(chooser, *last_file);
            }
            g_free(dir);
        }
    }
    return ok;
}


/** \brief  Remember the folder of a file for the dialogs of a group
 *
 * \param[in]   filename    file that was opened or saved
 * \param[in]   group       dialog group
 * \param[out]  last_file   last file selected in this dialog, or `NULL`
 */
void lastdir_remember_file(const char *filename, lastdir_group_t group, gchar **last_file)
{
    gchar *dir;

    if (filename == NULL) {
        return;
    }
    dir = g_path_get_dirname(filename);
    group_set(group, dir);
    group_save(group);
    g_free(dir);

    if (last_file != NULL) {
        g_free(*last_file);
        *last_file = g_strdup(filename);
    }
}


/** \brief  Remember the folder of a dialog's file for the dialogs of its group
 *
 * \param[in]   widget      GtkFileChooser widget
 * \param[in]   group       dialog group
 * \param[out]  last_file   last file selected in this dialog, or `NULL`
 */
void lastdir_remember(GtkWidget *widget, lastdir_group_t group, gchar **last_file)
{
    gchar *filename = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(widget));

    lastdir_remember_file(filename, group, last_file);
    g_free(filename);
}


/** \brief  Free the folders of all groups
 */
void lastdir_groups_shutdown(void)
{
    int i;

    for (i = 0; i < LASTDIR_GROUPS; i++) {
        g_free(group_dir[i]);
        g_free(group_start[i]);
        group_dir[i] = NULL;
        group_start[i] = NULL;
        group_read[i] = FALSE;
    }
}
