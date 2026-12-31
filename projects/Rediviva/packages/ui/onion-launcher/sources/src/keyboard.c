#include "keyboard.h"

#include "util.h"

#include <ctype.h>
#include <string.h>

/* Letter page. The last row is the action bar. */
static const char *const LETTER_ROWS[] = {
    "1234567890",
    "qwertyuiop",
    "asdfghjkl",
    "zxcvbnm",
};
#define LETTER_ROW_COUNT 4

/* Symbols cover the old keypad set (- _ . @ ! # $ %) and the rest of
   printable ASCII that a Wi-Fi password commonly uses. */
static const char *const SYMBOL_ROWS[] = {
    "!@#$%^&*()",
    "-_=+[]{}\\|",
    ";:'\",.<>/?",
    "~`",
};
#define SYMBOL_ROW_COUNT 4

static const char *const ACTION_LABELS[] = {"Shift", "Sym", "Space", "Delete", "OK"};
#define ACTION_COUNT 5

static int letter_page(const Keyboard *kb)
{
    return kb && !kb->symbols;
}

void keyboard_open(Keyboard *kb, KeyboardUse use, const char *initial)
{
    if (!kb)
        return;
    memset(kb, 0, sizeof(*kb));
    kb->use = use;
    if (initial && initial[0])
        str_copy(kb->text, sizeof(kb->text), initial);
}

int keyboard_row_count(const Keyboard *kb)
{
    (void)kb;
    return 5;
}

int keyboard_col_count(const Keyboard *kb, int row)
{
    if (!kb || row < 0 || row >= keyboard_row_count(kb))
        return 0;
    if (row == 4)
        return ACTION_COUNT;
    if (letter_page(kb))
        return (int)strlen(LETTER_ROWS[row]);
    return (int)strlen(SYMBOL_ROWS[row]);
}

static char shown_letter(const Keyboard *kb, char letter)
{
    if (kb && kb->shift && letter >= 'a' && letter <= 'z')
        return (char)(letter - 'a' + 'A');
    return letter;
}

const char *keyboard_label(const Keyboard *kb, int row, int col, char *buf, size_t buf_len)
{
    const char *src;
    if (!buf || buf_len == 0)
        return "";
    buf[0] = '\0';
    if (!kb || row < 0 || col < 0 || col >= keyboard_col_count(kb, row))
        return buf;
    if (row == 4) {
        if (col == 1)
            str_copy(buf, buf_len, kb->symbols ? "ABC" : "Sym");
        else if (col == 4)
            str_copy(buf, buf_len, kb->use == KEYBOARD_WIFI ? "Connect" : "Done");
        else
            str_copy(buf, buf_len, ACTION_LABELS[col]);
        return buf;
    }
    src = letter_page(kb) ? LETTER_ROWS[row] : SYMBOL_ROWS[row];
    buf[0] = shown_letter(kb, src[col]);
    buf[1] = '\0';
    return buf;
}

KeyboardAction keyboard_action(const Keyboard *kb, int row, int col, char *ch)
{
    const char *src;
    if (ch)
        *ch = '\0';
    if (!kb || row < 0 || col < 0 || col >= keyboard_col_count(kb, row))
        return KEY_NONE;
    if (row == 4) {
        if (col == 0)
            return KEY_SHIFT;
        if (col == 1)
            return KEY_SYMBOLS;
        if (col == 2)
            return KEY_SPACE;
        if (col == 3)
            return KEY_DELETE;
        return KEY_CONFIRM;
    }
    src = letter_page(kb) ? LETTER_ROWS[row] : SYMBOL_ROWS[row];
    if (ch)
        *ch = shown_letter(kb, src[col]);
    return KEY_CHAR;
}

void keyboard_move(Keyboard *kb, int dx, int dy)
{
    int cols;
    if (!kb)
        return;
    kb->row += dy;
    if (kb->row < 0)
        kb->row = 0;
    if (kb->row >= keyboard_row_count(kb))
        kb->row = keyboard_row_count(kb) - 1;
    cols = keyboard_col_count(kb, kb->row);
    if (cols < 1)
        cols = 1;
    kb->col += dx;
    if (kb->col < 0)
        kb->col = 0;
    if (kb->col >= cols)
        kb->col = cols - 1;
}

int keyboard_name_char_ok(char c)
{
    unsigned char u = (unsigned char)c;
    return isalnum(u) || c == ' ' || c == '-' || c == '_';
}

int keyboard_wifi_char_ok(char c)
{
    unsigned char u = (unsigned char)c;
    return u >= 0x20 && u <= 0x7E;
}

void keyboard_sanitize_name(char *dst, size_t dst_len, const char *src)
{
    size_t n = 0;
    if (!dst || dst_len == 0)
        return;
    dst[0] = '\0';
    if (!src)
        return;
    while (*src && n + 1 < dst_len) {
        if (keyboard_name_char_ok(*src))
            dst[n++] = *src;
        src++;
    }
    dst[n] = '\0';
    /* Drop leading and trailing spaces so the folder name stays tidy. */
    while (n > 0 && dst[n - 1] == ' ')
        dst[--n] = '\0';
    {
        size_t start = 0;
        while (dst[start] == ' ')
            start++;
        if (start > 0)
            memmove(dst, dst + start, n - start + 1);
    }
}

void keyboard_type(Keyboard *kb, char letter)
{
    size_t n;
    if (!kb)
        return;
    if (kb->use == KEYBOARD_NAME) {
        if (!keyboard_name_char_ok(letter))
            return;
    } else if (!keyboard_wifi_char_ok(letter)) {
        return;
    }
    n = strlen(kb->text);
    if (n + 1 >= sizeof(kb->text))
        return;
    /* Theme names stay short enough for a folder. */
    if (kb->use == KEYBOARD_NAME && n >= 48)
        return;
    kb->text[n] = letter;
    kb->text[n + 1] = '\0';
}

void keyboard_delete(Keyboard *kb)
{
    size_t n;
    if (!kb)
        return;
    n = strlen(kb->text);
    if (n > 0)
        kb->text[n - 1] = '\0';
}

int keyboard_shortcut(Keyboard *kb, KeyboardAction action)
{
    int cols;
    if (!kb)
        return 0;
    if (action == KEY_SHIFT) {
        kb->shift = !kb->shift;
        return 0;
    }
    if (action == KEY_SYMBOLS) {
        kb->symbols = !kb->symbols;
        cols = keyboard_col_count(kb, kb->row);
        if (kb->col >= cols)
            kb->col = cols > 0 ? cols - 1 : 0;
        return 0;
    }
    if (action == KEY_SPACE) {
        keyboard_type(kb, ' ');
        return 0;
    }
    if (action == KEY_DELETE) {
        keyboard_delete(kb);
        return 0;
    }
    if (action == KEY_CONFIRM)
        return 1;
    return 0;
}

int keyboard_press(Keyboard *kb)
{
    KeyboardAction action;
    char ch = 0;
    if (!kb)
        return 0;
    action = keyboard_action(kb, kb->row, kb->col, &ch);
    if (action == KEY_CHAR) {
        keyboard_type(kb, ch);
        return 0;
    }
    return keyboard_shortcut(kb, action);
}
