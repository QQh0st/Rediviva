#ifndef ONION_UI_H
#define ONION_UI_H

/* Run the launcher. Returns 0 on a clean quit. */
int ui_run(void);

/* Draw the home screen and the first ROM list to PPM files. SDL is forced offscreen. */
int ui_dump(const char *home_ppm, const char *systems_ppm, const char *roms_ppm);

/* Draw Settings once, offscreen. The first row is the selection. */
int ui_dump_settings(const char *settings_ppm);

/* Draw home and the system grid while the selection moves, and check the pixels. */
int ui_dump_navigation(const char *dir);

/* Draw Wi-Fi, Bluetooth, Services, and Game Info. Checks that those lists
   do not fall back to 2-letter glyphs, that Root Password is on screen,
   and that the info description clips above the footer rule. */
int ui_dump_lists(const char *dir);

/* Theme Creator, keyboard, hex entry, large list, and hidden status icons. */
int ui_dump_theme_creator(const char *dir);

#endif
