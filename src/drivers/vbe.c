#include "drivers/vbe.h"
#include "mm/paging.h"
#include "mm/heap.h"
#include "gui/font.h"
#include "libc/mem.h"

#define VBE_INFO_ADDR    0x6000u
#define VBE_VIRTUAL_BASE 0xE0000000u

static vbe_mode_info_t* vbe_info = (vbe_mode_info_t*)VBE_INFO_ADDR;
static uint8_t* frame_buffer = 0;
static uint8_t* back_buffer  = 0;
static uint32_t fb_size      = 0;
static bool     vbe_ready    = false;

void vbe_init(void)
{
    vbe_ready = false;

    if (vbe_info->phys_base == 0 || vbe_info->width == 0 ||
        vbe_info->height == 0 || vbe_info->pitch == 0 || vbe_info->bpp != 32)
    {
        return;
    }

    fb_size = (uint32_t)vbe_info->height * (uint32_t)vbe_info->pitch;
    uint32_t pages = (fb_size + PAGE_SIZE - 1u) / PAGE_SIZE;

    for (uint32_t i = 0; i < pages; i++)
    {
        uint32_t phys = vbe_info->phys_base + (i * PAGE_SIZE);
        uint32_t virt = VBE_VIRTUAL_BASE + (i * PAGE_SIZE);
        if (!map_page_mmio(virt, phys, PTE_PRESENT | PTE_RW))
        {
            return;
        }
    }
    frame_buffer = (uint8_t*)VBE_VIRTUAL_BASE;

    // Allocate RAM back buffer; fall back to direct MMIO if heap allocation fails
    back_buffer = (uint8_t*)kmalloc(fb_size);
    if (back_buffer == 0)
    {
        back_buffer = frame_buffer;
    }
    vbe_ready = true;
}

bool vbe_is_ready(void)
{
    return vbe_ready;
}

void vbe_flush(void)
{
    if (!vbe_ready || back_buffer == frame_buffer) return;
    memcpy(frame_buffer, back_buffer, fb_size);
}

void vbe_flush_rect(uint32_t x, uint32_t y, uint32_t width, uint32_t height)
{
    if (!vbe_ready || back_buffer == frame_buffer || width == 0 || height == 0)
        return;

    uint32_t screen_w = (uint32_t)vbe_info->width;
    uint32_t screen_h = (uint32_t)vbe_info->height;
    if (x >= screen_w || y >= screen_h) return;

    uint32_t max_w = screen_w - x;
    uint32_t max_h = screen_h - y;
    if (width > max_w)  width  = max_w;
    if (height > max_h) height = max_h;

    uint32_t pitch      = (uint32_t)vbe_info->pitch;
    uint32_t copy_bytes = width * 4u;

    for (uint32_t row = 0; row < height; row++)
    {
        uint32_t offset = ((y + row) * pitch) + (x * 4u);
        memcpy(frame_buffer + offset, back_buffer + offset, copy_bytes);
    }
}

void put_pixel(uint32_t x, uint32_t y, uint32_t color)
{
    if (!vbe_ready || x >= vbe_info->width || y >= vbe_info->height) return;

    uint32_t offset = (y * (uint32_t)vbe_info->pitch) + (x * 4u);
    *(uint32_t*)(back_buffer + offset) = color;
}

void vbe_fill_rect(uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t color)
{
    if (!vbe_ready || width == 0 || height == 0) return;

    uint32_t screen_w = (uint32_t)vbe_info->width;
    uint32_t screen_h = (uint32_t)vbe_info->height;
    if (x >= screen_w || y >= screen_h) return;

    uint32_t max_w = screen_w - x;
    uint32_t max_h = screen_h - y;
    if (width > max_w)  width  = max_w;
    if (height > max_h) height = max_h;

    uint32_t pitch = (uint32_t)vbe_info->pitch;

    for (uint32_t row = 0; row < height; row++)
    {
        uint32_t* dst = (uint32_t*)(back_buffer + ((y + row) * pitch) + (x * 4u));
        for (uint32_t col = 0; col < width; col++)
        {
            dst[col] = color;
        }
    }
}

void vbe_draw_rect(uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t color)
{
    if (!vbe_ready || width == 0 || height == 0) return;

    vbe_fill_rect(x, y, width, 1u, color);                   // Top edge
    vbe_fill_rect(x, y + height - 1u, width, 1u, color);     // Bottom edge
    vbe_fill_rect(x, y, 1u, height, color);                  // Left edge
    vbe_fill_rect(x + width - 1u, y, 1u, height, color);     // Right edge
}

uint32_t vbe_get_width(void)
{
    return (uint32_t)vbe_info->width;
}

uint32_t vbe_get_height(void)
{
    return (uint32_t)vbe_info->height;
}

void vbe_clear_screen(uint32_t color)
{
    if (!vbe_ready) return;
    vbe_fill_rect(0, 0, vbe_get_width(), vbe_get_height(), color);
}

void vbe_draw_char(uint32_t x, uint32_t y, char c, uint32_t fg, uint32_t bg)
{
    if (!vbe_ready) return;

    uint32_t screen_w = (uint32_t)vbe_info->width;
    uint32_t screen_h = (uint32_t)vbe_info->height;
    if (x >= screen_w || y >= screen_h) return;

    uint8_t glyph = (uint8_t)c;
    if (glyph >= 128u) glyph = '?';

    // Fast scanline path when the entire 8x16 glyph fits on screen
    if (x + FONT_WIDTH <= screen_w && y + FONT_HEIGHT <= screen_h)
    {
        uint32_t pitch = (uint32_t)vbe_info->pitch;
        for (uint32_t row = 0; row < FONT_HEIGHT; row++)
        {
            uint8_t row_data = font[glyph][row];
            uint32_t* dst = (uint32_t*)(back_buffer + ((y + row) * pitch) + (x * 4u));
            for (uint32_t col = 0; col < FONT_WIDTH; col++)
            {
                dst[col] = (row_data & (1u << (7u - col))) ? fg : bg;
            }
        }
        return;
    }

    // Clipped fallback near right/bottom screen edges
    for (uint32_t row = 0; row < FONT_HEIGHT; row++)
    {
        uint8_t row_data = font[glyph][row];
        for (uint32_t col = 0; col < FONT_WIDTH; col++)
        {
            uint32_t pixel_color = (row_data & (1u << (7u - col))) ? fg : bg;
            put_pixel(x + col, y + row, pixel_color);
        }
    }
}

void vbe_draw_string(uint32_t x, uint32_t y, const char* str, uint32_t fg, uint32_t bg)
{
    if (!vbe_ready || str == 0) return;

    uint32_t start_x  = x;
    uint32_t cur_x    = x;
    uint32_t cur_y    = y;
    uint32_t screen_w = vbe_get_width();

    while (*str)
    {
        char ch = *str++;

        if (ch == '\n')
        {
            cur_x = start_x;
            cur_y += FONT_HEIGHT;
            continue;
        }
        if (ch == '\r')
        {
            cur_x = start_x;
            continue;
        }
        if (ch == '\t')
        {
            uint32_t col    = (cur_x - start_x) / FONT_WIDTH;
            uint32_t spaces = 4u - (col % 4u);

            for (uint32_t i = 0; i < spaces; i++)
            {
                if (cur_x + FONT_WIDTH > screen_w)
                {
                    cur_x = start_x;
                    cur_y += FONT_HEIGHT;
                }
                vbe_draw_char(cur_x, cur_y, ' ', fg, bg);
                cur_x += FONT_WIDTH;
            }
            continue;
        }

        if (cur_x + FONT_WIDTH > screen_w)
        {
            cur_x = start_x;
            cur_y += FONT_HEIGHT;
        }

        vbe_draw_char(cur_x, cur_y, ch, fg, bg);
        cur_x += FONT_WIDTH;
    }
}