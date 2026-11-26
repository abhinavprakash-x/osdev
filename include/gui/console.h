#pragma once
#include <stddef.h>
#include <stdint.h>

#define CONSOLE_SCROLLBACK_LINES 200u
#define CONSOLE_MAX_COLS         160u

#define CONSOLE_DEFAULT_FG       0x0055FF55u // Light Green
#define CONSOLE_DEFAULT_BG       0x00000000u // Black

void console_init(void);
void console_set_color(uint32_t fg, uint32_t bg);

void clear_screen(void);
void putchar(char c);
void print(const char* s);

void console_scroll_up(size_t lines);
void console_scroll_down(size_t lines);