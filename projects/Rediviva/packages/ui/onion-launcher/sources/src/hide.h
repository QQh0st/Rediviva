#ifndef ONION_HIDE_H
#define ONION_HIDE_H

#include <stddef.h>

/* Ports, ScummVM, and PICO-8 can be left off Games, Recents, and
   Favorites. The flag lives in system.cfg as launcher.hide.ports,
   launcher.hide.scummvm, or launcher.hide.pico8. Hiding never deletes
   or moves ROM files. */

/* Path of system.cfg. ONION_SYSTEM_CFG wins so host tests can use a
   temporary file. The device path is the default. */
void hide_cfg_path(char *dst, size_t dst_len);

/* 1 when the name is PICO-8. The device es_systems entry and the rom
   folder are pico-8. The theme stem and older ids are pico8. Both
   names are the same system. */
int hide_is_pico8(const char *system_id);

/* 1 when that system id is hidden. Unknown ids are never hidden. */
int hide_system_hidden(const char *system_id);

/* 1 when Recents or Favorites should skip this entry. The system field
   is checked first. A missing system still matches a /ports/,
   /scummvm/, /pico-8/, or /pico8/ path segment. */
int hide_entry_hidden(const char *system_id, const char *rompath);

/* Write launcher.hide.ports=1, launcher.hide.scummvm=1, or
   launcher.hide.pico8=1. Creates the config file when it is missing.
   Other keys stay as they are. Returns 0 on success. */
int hide_system(const char *system_id);

/* Write the matching key as 0. Returns 0 on success. */
int hide_unhide_system(const char *system_id);

/* 1 when Ports, ScummVM, or PICO-8 is hidden. Hidden Systems is shown
   only then. */
int hide_any_hidden(void);

/* Fill ids[] with the hidden system ids, Ports first, then ScummVM,
   then PICO-8. Returns the count. */
int hide_list_hidden(char ids[][16], int max_ids);

/* Menu label for a hidden system id. */
void hide_system_label(const char *system_id, char *dst, size_t dst_len);

#endif
