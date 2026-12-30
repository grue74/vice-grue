/*
 * fsdevice-filename.c - File system device.
 *
 * Written by
 *  groepaz <groepaz@gmx.net>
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

/* #define DEBUGFILENAME */

#include "vice.h"

#include <string.h>

#include "archdep.h"
#include "cbmdos.h"
#include "charset.h"
#include "fsdevice-resources.h"
#include "fsdevicetypes.h"
#include "lib.h"
#include "log.h"
#include "resources.h"
#include "util.h"
#include "vdrive.h"

#include "fsdevice-filename.h"


#ifdef DEBUGFILENAME
#define DBG(x)  printf x
#else
#define DBG(x)
#endif

/* A lot of programs will not work right with filenames that are longer than 16
   characters, so we must shorten them somehow. unfortunately this is less than
   trivial :/

   - when creating a new file, we can just pad the name to 16 characters. this
     is pretty much what a real CBM drive would do and should cause no side
     effects.

   - when listing the directory, we create a short filename using a simple
     algorithm:

     - count the number of files that are the same for the first 14 chars
     - replace the last two chars by a) a marker that represents the counter for
       the current file and b) a character that is valid in a petscii filename,
       but invalid on the host filesystem.

    for example:

        1234567890123456789012              1234567890123456
        testfoobartestest.prg   becomes     testfoobartest0/
        testfoobartestAB.prg    becomes     testfoobartest1/

   - when opening an existing file, we iterate through the current work
     directory, convert each filename to a short name using the algorithm above,
     and then compare if the result matches the filename we want to open. if so,
     we can use the long name of the file to open it.

    all functions below should be completely transparent (ie not change the
    provided names in any way) when "FSDeviceLongNames" is set to "1".

*/

/* character to be used as a marker for long names. this must be a valid character
   in a petscii filename, but an invalid character in the host filesystem. in
   practise that means we have to use the forward slash, as this is the only
   invalid character in filenames on linux. */
#define LONGNAMEMARKER '/'

/* "FSDevice<n>HidePRG": the .prg at the end of a file's name on the host is not
   part of its name on the drive.  GAME.PRG is listed as GAME and can be opened,
   renamed, deleted and overwritten as GAME, and still as GAME.PRG.  If there is
   a GAME as well, both keep their full names. */

#define PRG_LENGTH 4

/* does the name end in .prg?  ASCII or PETSCII */
int fsdevice_has_prg(const char *name)
{
    size_t len = strlen(name);

    /* PETSCII has the lower case letters at the upper case ones of ASCII, and
       the upper case letters 0x80 higher */
    if (len > PRG_LENGTH && name[len - 4] == '.') {
        return ((name[len - 3] & 0x5f) == 'P')
            && ((name[len - 2] & 0x5f) == 'R')
            && ((name[len - 1] & 0x5f) == 'G');
    }
    return 0;
}

static int name_exists(const char *path, const char *name, const char *ext)
{
    char *full = util_concat(path, ARCHDEP_DIR_SEP_STR, name, ext, NULL);
    int exists = archdep_file_exists(full);

    lib_free(full);
    return exists;
}

/* removes the .prg from a name on the host (ASCII), returns 1 if it did.
   Directories keep theirs. */
int fsdevice_hide_prg(vdrive_t *vdrive, const char *path, char *name)
{
    size_t len = strlen(name);
    size_t filelen;
    unsigned int isdir = 0;
    char *full;

    if (!fsdevice_hide_prg_enabled[vdrive->unit - 8] || !fsdevice_has_prg(name)) {
        return 0;
    }
    full = util_concat(path, ARCHDEP_DIR_SEP_STR, name, NULL);
    archdep_stat(full, &filelen, &isdir);
    lib_free(full);
    if (isdir) {
        return 0;
    }
    name[len - PRG_LENGTH] = '\0';
    if (name_exists(path, name, NULL)) {
        name[len - PRG_LENGTH] = '.';
        return 0;
    }
    return 1;
}

/*
    convert real (long) name into shortened representation

    mode    0 - name is ASCII
            1 - name is PETSCII
*/

#define MAXDIRPOSMARK (10+26+26)

static int _limit_longname(archdep_dir_t *archdep_dir, vdrive_t *vdrive, char *longname, int mode)
{
    const char *direntry;
    char newname[ARCHDEP_PATH_MAX];
    int longnames;
    int dirpos = 0;
    int tmppos;
    char *dirposmark[2] = {
        "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ",
        "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"};

    DBG(("limit_longname enter '%s' mode: %d\n", longname, mode));
    if (resources_get_int("FSDeviceLongNames", &longnames) < 0) {
        return -1;
    }

    if (!longnames) {
        if (strlen(longname) > 16) {
            tmppos = archdep_telldir(archdep_dir);
            archdep_rewinddir(archdep_dir);

            while(1) {
                direntry = archdep_readdir(archdep_dir);
                if (direntry == NULL) {
                    break;
                }
                strcpy(newname, direntry);
                if (mode) {
                    charset_petconvstring((uint8_t *)newname, CONVERT_TO_PETSCII);   /* ASCII name to PETSCII */
                }
                if (!strncmp(newname, longname, 14)) {
                    dirpos++;
                    /* handle max count */
                    if (dirpos == MAXDIRPOSMARK) {
                        log_error(LOG_DEFAULT, "could not make a unique short name for '%s'", longname);
                        archdep_seekdir(archdep_dir, tmppos);
                        return -1;
                    }
                    DBG(("limit_longname found partial '%s'\n", longname));
                    /* the long name comes without .prg if that is hidden */
                    strcpy(newname, direntry);
                    fsdevice_hide_prg(vdrive, fsdevice_get_path(vdrive->unit), newname);
                    if (mode) {
                        charset_petconvstring((uint8_t *)newname, CONVERT_TO_PETSCII);
                    }
                }
                DBG(("limit_longname>%d '%s'->'%s' (%s)\n", dirpos, direntry, newname, longname));
                if (!strcmp(newname, longname)) {
                    DBG(("limit_longname found full '%s'\n", longname));
                    longname[14] = dirposmark[mode][dirpos];
                    longname[15] = LONGNAMEMARKER;
                    longname[16] = 0;
                    break;
                }
            }
            archdep_seekdir(archdep_dir, tmppos);
        }
    }
    DBG(("limit_longname return '%s'\n", longname));

    return 0;
}

static int limit_longname(vdrive_t *vdrive, char *longname, int mode)
{
    archdep_dir_t *archdep_dir;
    char *prefix;
    int ret = -1;

    prefix = fsdevice_get_path(vdrive->unit);
    DBG(("limit_longname path '%s'\n", prefix));

    archdep_dir = archdep_opendir(prefix, ARCHDEP_OPENDIR_ALL_FILES);
    if (archdep_dir != NULL) {
        /* autostart gives the name with its .prg */
        if (strlen(longname) > 16 && fsdevice_has_prg(longname)) {
            if (mode) {
                charset_petconvstring((uint8_t *)longname, CONVERT_TO_ASCII);
            }
            fsdevice_hide_prg(vdrive, prefix, longname);
            if (mode) {
                charset_petconvstring((uint8_t *)longname, CONVERT_TO_PETSCII);
            }
        }
        ret = _limit_longname(archdep_dir, vdrive, longname, mode);
        archdep_closedir(archdep_dir);
    }
    return ret;
}

/*
    convert shortened name into the actual (long) name

    mode    0 - name is ASCII
            1 - name is PETSCII
*/

static char *expand_shortname(vdrive_t *vdrive, char *shortname, int mode)
{
    archdep_dir_t *host_dir;
    const char *direntry;
    char *prefix;
    char *longname;
    int longnames;

    /* no name given, e.g. "CD" or "RD" without a colon */
    if (shortname == NULL) {
        return NULL;
    }

    if (resources_get_int("FSDeviceLongNames", &longnames) < 0) {
        longnames = 0;
    }

    DBG(("expand_shortname shortname '%s' mode: %d\n", shortname, mode));

    /* get a buffer for the new name */
    longname = lib_malloc(ARCHDEP_PATH_MAX);

    prefix = fsdevice_get_path(vdrive->unit);

    if (!longnames || fsdevice_hide_prg_enabled[vdrive->unit - 8]) {
        DBG(("expand_shortname path '%s'\n", prefix));

        host_dir = archdep_opendir(prefix, ARCHDEP_OPENDIR_ALL_FILES);
        if (host_dir == NULL) {
            lib_free(longname);
            return NULL;
        }

        while(1) {
            direntry = archdep_readdir(host_dir);
            if (direntry == NULL) {
                break;
            }
            /* create the short name for this entry and see if it matches */
            strcpy(longname, direntry);
            fsdevice_hide_prg(vdrive, prefix, longname);
            _limit_longname(host_dir, vdrive, longname, 0);
            if (mode) {
                charset_petconvstring((uint8_t *)longname, CONVERT_TO_PETSCII);   /* ASCII name to PETSCII */
            }
            DBG(("expand_shortname>'%s'->'%s'('%s')\n", direntry, longname, shortname));
            if (!strcmp(longname, shortname)) {
                strcpy(longname, direntry);
                if (mode) {
                    charset_petconvstring((uint8_t *)longname, CONVERT_TO_PETSCII);   /* ASCII name to PETSCII */
                }
                archdep_closedir(host_dir);
                return longname;
            }
        }
        archdep_closedir(host_dir);
    }
    /* copy original string to the new name */
    strcpy(longname, shortname);

    if (fsdevice_hide_prg_enabled[vdrive->unit - 8] && *shortname != '\0') {
        /* a host that ignores upper and lower case may still find it */
        if (mode) {
            charset_petconvstring((uint8_t *)longname, CONVERT_TO_ASCII);
        }
        if (!name_exists(prefix, longname, NULL) && name_exists(prefix, longname, ".prg")) {
            strcat(longname, ".prg");
            if (mode) {
                charset_petconvstring((uint8_t *)longname, CONVERT_TO_PETSCII);
            }
        } else {
            strcpy(longname, shortname);
        }
    }
    DBG(("expand_shortname return '%s'\n", longname));
    return longname;
}


/* takes a short name and returns a pointer to a long name

    shortname: pointer to PETSCII string (filename)
*/
char *fsdevice_expand_shortname(vdrive_t *vdrive, char *name)
{
#ifdef DEBUGFILENAME
    char *ptr = expand_shortname(vdrive, name, 1);
    DBG(("fsdevice_expand_shortname '%s' (%02x) -> '%s'\n", name, (unsigned char)name[14], ptr));
    return ptr;
#else
    return expand_shortname(vdrive, name, 1);
#endif
}

/* takes a short name and returns a pointer to a long name

    shortname: pointer to ASCII string (filename)
*/
char *fsdevice_expand_shortname_ascii(vdrive_t *vdrive, char *name)
{
#ifdef DEBUGFILENAME
    char *ptr = expand_shortname(vdrive, name, 1);
    DBG(("fsdevice_expand_shortname_ascii '%s' (%02x) -> '%s'\n", name, (unsigned char)name[14], ptr));
    return ptr;
#else
    return expand_shortname(vdrive, name, 0);
#endif
}


/* finds the first file whose name in the directory listing matches a pattern

    name: pointer to PETSCII string (pattern)

    returns the PETSCII name of the file, or NULL
*/
char *fsdevice_expand_wildcard(vdrive_t *vdrive, const char *name)
{
    char *prefix = fsdevice_get_path(vdrive->unit);
    archdep_dir_t *host_dir = archdep_opendir(prefix, ARCHDEP_OPENDIR_ALL_FILES);
    const char *direntry;
    char *found = NULL;
    uint8_t *pattern;

    if (host_dir == NULL) {
        return NULL;
    }
    pattern = cbmdos_dir_slot_create(name, (unsigned int)strlen(name));

    while (found == NULL && (direntry = archdep_readdir(host_dir)) != NULL) {
        char shown[ARCHDEP_PATH_MAX];
        uint8_t *slot;

        strcpy(shown, direntry);
        fsdevice_hide_prg(vdrive, prefix, shown);
        _limit_longname(host_dir, vdrive, shown, 0);
        charset_petconvstring((uint8_t *)shown, CONVERT_TO_PETSCII);

        slot = cbmdos_dir_slot_create(shown, (unsigned int)strlen(shown));
        if (cbmdos_parse_wildcard_compare(pattern, slot) > 0) {
            char *full = util_concat(prefix, ARCHDEP_DIR_SEP_STR, direntry, NULL);
            size_t len;
            unsigned int isdir;

            if (archdep_stat(full, &len, &isdir) == 0 && !isdir) {
                found = lib_strdup(direntry);
                charset_petconvstring((uint8_t *)found, CONVERT_TO_PETSCII);
            }
            lib_free(full);
        }
        lib_free(slot);
    }

    lib_free(pattern);
    archdep_closedir(host_dir);
    return found;
}


/* limit a filename length to 16 characters. works in-place, ie it changes
   the input string

   used when listing the directory, in this case we must create a unique short
   name that can be expanded to the full long name later.

   name: pointer to PETSCII string (filename)
*/
int fsdevice_limit_namelength(vdrive_t *vdrive, uint8_t *name)
{
    return limit_longname(vdrive, (char*)name, 1);
}

/* limit a filename length to 16 characters. works in-place, ie it changes
   the input string

   used when listing the directory, in this case we must create a unique short
   name that can be expanded to the full long name later.

   name: pointer to ASCII string (filename)
*/
int fsdevice_limit_namelength_ascii(vdrive_t *vdrive, char *name)
{
    return limit_longname(vdrive, name, 0);
}

/* limit a filename length to 16 characters. works in-place, ie it changes
   the input string

    used when creating a file. in this case we can simply cut off the long
    name after 16 chars - just like a real CBM drive would do.
*/
int fsdevice_limit_createnamelength(vdrive_t *vdrive, char *name)
{
    int longnames;

    /* no name given, e.g. "MD" without a colon */
    if (name == NULL) {
        return -1;
    }

    if (resources_get_int("FSDeviceLongNames", &longnames) < 0) {
        return -1;
    }

    if (!longnames) {
        if (strlen((char*)name) > 16) {
            name[16] = 0;
        }
    }
    return 0;
}
