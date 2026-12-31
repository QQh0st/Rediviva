#ifndef ONION_KEYBOARD_H
#define ONION_KEYBOARD_H

#include <stddef.h>

typedef enum KeyboardUse {
    KEYBOARD_WIFI = 0,
    KEYBOARD_NAME
} KeyboardUse;

typedef enum KeyboardAction {
    KEY_NONE = 0,
    KEY_CHAR,
    KEY_SHIFT,
    KEY_SYMBOLS,
    KEY_SPACE,
    KEY_DELETE,
    KEY_CONFIRM
} KeyboardAction;

typedef struct Keyboard {
    KeyboardUse use;
    int symbols;
    int shift;
    int row;
    int col;
    char text[80];
} Keyboard;

void keyboard_open(Keyboard *kb, KeyboardUse use, const char *initial);
int keyboard_row_count(const Keyboard *kb);
int keyboard_col_count(const Keyboard *kb, int row);
/* Label drawn on a key. Action keys return words such as "Shift". */
const char *keyboard_label(const Keyboard *kb, int row, int col, char *buf, size_t buf_len);
KeyboardAction keyboard_action(const Keyboard *kb, int row, int col, char *ch);
void keyboard_move(Keyboard *kb, int dx, int dy);
/* Apply the focused key. Returns 1 when Confirm was pressed. */
int keyboard_press(Keyboard *kb);
/* Apply Space, Delete, Shift, Sym, or Confirm without moving focus.
   Returns 1 when Confirm was pressed. */
int keyboard_shortcut(Keyboard *kb, KeyboardAction action);
void keyboard_type(Keyboard *kb, char letter);
void keyboard_delete(Keyboard *kb);

/* Folder-safe theme names: letters, digits, space, hyphen, underscore. */
int keyboard_name_char_ok(char c);
void keyboard_sanitize_name(char *dst, size_t dst_len, const char *src);
int keyboard_wifi_char_ok(char c);

#endif
