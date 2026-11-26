/*
 * Framebuffer Console
 * Renders a scrollable text terminal on top of the VBE framebuffer,
 * with a 200-line history buffer and early-boot log buffering.
 */

#include "gui/console.h"
#include "gui/font.h"
#include "drivers/vbe.h"
#include "drivers/port_io.h"
#include "libc/mem.h"
#include <stdbool.h>

#define EARLY_LOG_CAPACITY 4096u

typedef struct {
    uint32_t fg;
    uint32_t bg;
    char     ch;
} console_cell_t;

static console_cell_t text_buffer[CONSOLE_SCROLLBACK_LINES][CONSOLE_MAX_COLS];

static char   early_log[EARLY_LOG_CAPACITY];
static size_t early_log_len = 0;
static bool   console_ready = false;

static size_t   active_cols   = 80u;
static size_t   visible_rows  = 25u;
static size_t   cur_row       = 0;
static size_t   cur_col       = 0;
static size_t   scroll_offset = 0;

static uint32_t current_fg = CONSOLE_DEFAULT_FG;
static uint32_t current_bg = CONSOLE_DEFAULT_BG;

static bool   cursor_drawn      = false;
static size_t cursor_screen_row = 0;
static size_t cursor_screen_col = 0;

static size_t get_bottom_view_start(void)
{
    return (cur_row >= visible_rows) ? (cur_row - (visible_rows - 1u)) : 0;
}

static void console_draw_cell(size_t screen_row, size_t screen_col,
                              const console_cell_t* cell, bool flush_cell)
{
    uint32_t px = (uint32_t)(screen_col * FONT_WIDTH);
    uint32_t py = (uint32_t)(screen_row * FONT_HEIGHT);

    vbe_draw_char(px, py, cell->ch, cell->fg, cell->bg);
    if (flush_cell)
    {
        vbe_flush_rect(px, py, FONT_WIDTH, FONT_HEIGHT);
    }
}

static void console_erase_cursor(bool flush_cell)
{
    if (!cursor_drawn) return;

    size_t bottom_start = get_bottom_view_start();
    if (scroll_offset > bottom_start) scroll_offset = bottom_start;
    size_t view_start = bottom_start - scroll_offset;

    size_t buf_row = view_start + cursor_screen_row;
    if (buf_row < CONSOLE_SCROLLBACK_LINES && cursor_screen_col < active_cols)
    {
        console_draw_cell(cursor_screen_row, cursor_screen_col,
                          &text_buffer[buf_row][cursor_screen_col], flush_cell);
    }

    cursor_drawn = false;
}

static void console_draw_cursor(bool flush_cell)
{
    if (scroll_offset > 0)
    {
        cursor_drawn = false;
        return;
    }

    size_t screen_row = (cur_row >= visible_rows) ? (visible_rows - 1u) : cur_row;
    size_t screen_col = cur_col;

    uint32_t px = (uint32_t)(screen_col * FONT_WIDTH);
    uint32_t py = (uint32_t)(screen_row * FONT_HEIGHT);

    vbe_fill_rect(px, py + FONT_HEIGHT - 2u, FONT_WIDTH, 2u, current_fg);

    cursor_screen_row = screen_row;
    cursor_screen_col = screen_col;
    cursor_drawn      = true;

    if (flush_cell)
    {
        vbe_flush_rect(px, py, FONT_WIDTH, FONT_HEIGHT);
    }
}

static void console_render_full(void)
{
    size_t bottom_start = get_bottom_view_start();
    if (scroll_offset > bottom_start) scroll_offset = bottom_start;

    size_t view_start = bottom_start - scroll_offset;

    for (size_t srow = 0; srow < visible_rows; srow++)
    {
        size_t buf_row = view_start + srow;
        for (size_t scol = 0; scol < active_cols; scol++)
        {
            console_draw_cell(srow, scol, &text_buffer[buf_row][scol], false);
        }
    }

    console_draw_cursor(false);
}

static void console_clear_grid(void)
{
    for (size_t r = 0; r < CONSOLE_SCROLLBACK_LINES; r++)
    {
        for (size_t c = 0; c < CONSOLE_MAX_COLS; c++)
        {
            text_buffer[r][c].ch = ' ';
            text_buffer[r][c].fg = current_fg;
            text_buffer[r][c].bg = current_bg;
        }
    }

    cur_row       = 0;
    cur_col       = 0;
    scroll_offset = 0;
    cursor_drawn  = false;
}

static void putchar_unlocked(char c, bool allow_flush)
{
    // -debugcon stdio
    // outb(0xE9, (uint8_t)c);

    if (!console_ready)
    {
        if (early_log_len < EARLY_LOG_CAPACITY)
        {
            early_log[early_log_len++] = c;
        }
        return;
    }

    // Ignore non-printable control characters other than \n, \r, \t, \b
    if (c != '\n' && c != '\r' && c != '\t' && c != '\b')
    {
        uint8_t uc = (uint8_t)c;
        if (uc < 0x20u || uc == 0x7Fu) return;
    }

    bool need_full_redraw = (scroll_offset != 0);

    if (allow_flush && !need_full_redraw)
    {
        console_erase_cursor(true);
    }

    scroll_offset = 0;

    if (c == '\n')
    {
        cur_col = 0;
        cur_row++;
        if (cur_row >= visible_rows) need_full_redraw = true;
    }
    else if (c == '\r')
    {
        cur_col = 0;
    }
    else if (c == '\t')
    {
        size_t next_col = (cur_col + 4u) & ~3u;
        if (next_col > active_cols) next_col = active_cols;

        while (cur_col < next_col)
        {
            text_buffer[cur_row][cur_col].ch = ' ';
            text_buffer[cur_row][cur_col].fg = current_fg;
            text_buffer[cur_row][cur_col].bg = current_bg;

            if (allow_flush && !need_full_redraw)
            {
                size_t srow = (cur_row >= visible_rows) ? (visible_rows - 1u) : cur_row;
                console_draw_cell(srow, cur_col, &text_buffer[cur_row][cur_col], true);
            }
            cur_col++;
        }

        if (cur_col >= active_cols)
        {
            cur_col = 0;
            cur_row++;
            if (cur_row >= visible_rows) need_full_redraw = true;
        }
    }
    else if (c == '\b')
    {
        if (cur_col == 0)
        {
            if (cur_row > 0)
            {
                if (cur_row >= visible_rows) need_full_redraw = true;
                cur_row--;
                cur_col = active_cols - 1u;
            }
        }
        else
        {
            cur_col--;
        }

        text_buffer[cur_row][cur_col].ch = ' ';
        text_buffer[cur_row][cur_col].fg = current_fg;
        text_buffer[cur_row][cur_col].bg = current_bg;

        if (allow_flush && !need_full_redraw)
        {
            size_t srow = (cur_row >= visible_rows) ? (visible_rows - 1u) : cur_row;
            console_draw_cell(srow, cur_col, &text_buffer[cur_row][cur_col], true);
        }
    }
    else
    {
        char glyph = ((uint8_t)c < 128u) ? c : '?';

        text_buffer[cur_row][cur_col].ch = glyph;
        text_buffer[cur_row][cur_col].fg = current_fg;
        text_buffer[cur_row][cur_col].bg = current_bg;

        if (allow_flush && !need_full_redraw)
        {
            size_t srow = (cur_row >= visible_rows) ? (visible_rows - 1u) : cur_row;
            console_draw_cell(srow, cur_col, &text_buffer[cur_row][cur_col], true);
        }

        cur_col++;
        if (cur_col >= active_cols)
        {
            cur_col = 0;
            cur_row++;
            if (cur_row >= visible_rows) need_full_redraw = true;
        }
    }

    // Shift the 200-line history buffer up by one line when full
    if (cur_row >= CONSOLE_SCROLLBACK_LINES)
    {
        size_t bytes_to_copy = (CONSOLE_SCROLLBACK_LINES - 1u) * CONSOLE_MAX_COLS * sizeof(console_cell_t);
        memcpy(&text_buffer[0][0], &text_buffer[1][0], bytes_to_copy);

        for (size_t scol = 0; scol < CONSOLE_MAX_COLS; scol++)
        {
            text_buffer[CONSOLE_SCROLLBACK_LINES - 1u][scol].ch = ' ';
            text_buffer[CONSOLE_SCROLLBACK_LINES - 1u][scol].fg = current_fg;
            text_buffer[CONSOLE_SCROLLBACK_LINES - 1u][scol].bg = current_bg;
        }

        cur_row = CONSOLE_SCROLLBACK_LINES - 1u;
        cur_col = 0;
        need_full_redraw = true;
    }

    if (allow_flush)
    {
        if (need_full_redraw)
        {
            console_render_full();
            vbe_flush();
        }
        else
        {
            console_draw_cursor(true);
        }
    }
}

void console_init(void)
{
    uint32_t eflags;
    __asm__ volatile ("pushfl; pop %0; cli" : "=r"(eflags) : : "memory");

    if (!vbe_is_ready())
    {
        __asm__ volatile ("push %0; popfl" : : "r"(eflags) : "memory", "cc");
        return;
    }

    active_cols  = (size_t)(vbe_get_width() / FONT_WIDTH);
    visible_rows = (size_t)(vbe_get_height() / FONT_HEIGHT);

    if (active_cols == 0) active_cols = 1u;
    if (active_cols > CONSOLE_MAX_COLS) active_cols = CONSOLE_MAX_COLS;

    if (visible_rows == 0) visible_rows = 1u;
    if (visible_rows > CONSOLE_SCROLLBACK_LINES) visible_rows = CONSOLE_SCROLLBACK_LINES;

    console_clear_grid();
    console_ready = true;

    // Replay all early boot logs captured before VBE/console came online
    size_t buffered = early_log_len;
    early_log_len = 0;
    for (size_t i = 0; i < buffered; i++)
    {
        putchar_unlocked(early_log[i], false);
    }

    vbe_clear_screen(current_bg);
    console_render_full();
    vbe_flush();

    __asm__ volatile ("push %0; popfl" : : "r"(eflags) : "memory", "cc");
}

void console_set_color(uint32_t fg, uint32_t bg)
{
    uint32_t eflags;
    __asm__ volatile ("pushfl; pop %0; cli" : "=r"(eflags) : : "memory");

    current_fg = fg;
    current_bg = bg;

    __asm__ volatile ("push %0; popfl" : : "r"(eflags) : "memory", "cc");
}

void clear_screen(void)
{
    uint32_t eflags;
    __asm__ volatile ("pushfl; pop %0; cli" : "=r"(eflags) : : "memory");

    if (!console_ready)
    {
        early_log_len = 0;
        __asm__ volatile ("push %0; popfl" : : "r"(eflags) : "memory", "cc");
        return;
    }

    console_clear_grid();
    vbe_clear_screen(current_bg);
    console_draw_cursor(false);
    vbe_flush();

    __asm__ volatile ("push %0; popfl" : : "r"(eflags) : "memory", "cc");
}

void putchar(char c)
{
    uint32_t eflags;
    __asm__ volatile ("pushfl; pop %0; cli" : "=r"(eflags) : : "memory");

    putchar_unlocked(c, true);

    __asm__ volatile ("push %0; popfl" : : "r"(eflags) : "memory", "cc");
}

void print(const char* s)
{
    if (s == 0) return;

    uint32_t eflags;
    __asm__ volatile ("pushfl; pop %0; cli" : "=r"(eflags) : : "memory");

    for (size_t i = 0; s[i] != '\0'; i++)
    {
        putchar_unlocked(s[i], true);
    }

    __asm__ volatile ("push %0; popfl" : : "r"(eflags) : "memory", "cc");
}

void console_scroll_up(size_t lines)
{
    uint32_t eflags;
    __asm__ volatile ("pushfl; pop %0; cli" : "=r"(eflags) : : "memory");

    if (console_ready)
    {
        size_t max_offset = get_bottom_view_start();
        if (scroll_offset + lines > max_offset) scroll_offset = max_offset;
        else scroll_offset += lines;

        console_render_full();
        vbe_flush();
    }

    __asm__ volatile ("push %0; popfl" : : "r"(eflags) : "memory", "cc");
}

void console_scroll_down(size_t lines)
{
    uint32_t eflags;
    __asm__ volatile ("pushfl; pop %0; cli" : "=r"(eflags) : : "memory");

    if (console_ready)
    {
        if (scroll_offset < lines) scroll_offset = 0;
        else scroll_offset -= lines;

        console_render_full();
        vbe_flush();
    }

    __asm__ volatile ("push %0; popfl" : : "r"(eflags) : "memory", "cc");
}