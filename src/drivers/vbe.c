#include "drivers/vbe.h"
#include "mm/paging.h"
#include "mm/heap.h"
#include "gui/font.h"

#define VBE_INFO_ADDR 0x6000
#define VBE_VIRTUAL_BASE 0xE0000000u 

static vbe_mode_info_t* vbe_info = (vbe_mode_info_t*)VBE_INFO_ADDR;
static uint8_t* frame_buffer;
// static uint8_t* back_buffer;

void vbe_init(void)
{
    // Calculate total bytes needed for the screen
    uint32_t fb_size = vbe_info->height * vbe_info->pitch;
    uint32_t pages = (fb_size + PAGE_SIZE - 1) / PAGE_SIZE;

    // Map the hardware framebuffer into kernel virtual space
    for (uint32_t i = 0; i < pages; i++)
    {
        uint32_t phys = vbe_info->phys_base + (i * PAGE_SIZE);
        uint32_t virt = VBE_VIRTUAL_BASE + (i * PAGE_SIZE);
        map_page_mmio(virt, phys, PTE_PRESENT | PTE_RW);
    }
    frame_buffer = (uint8_t*)VBE_VIRTUAL_BASE;

    // Allocate a back buffer in kernel heap
    // back_buffer = (uint8_t*)kmalloc(fb_size);
}

void put_pixel(uint32_t x, uint32_t y, uint32_t color)
{
    if (x >= vbe_info->width || y >= vbe_info->height) return;
    
    // 32-bit mode uses exactly 4 bytes per pixel
    uint32_t offset = (y * vbe_info->pitch) + (x * 4);
    *(uint32_t*)(frame_buffer + offset) = color;
}

void vbe_draw_rect(uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t color)
{
    for(uint32_t i = x; i < x + width; i++)
        put_pixel(i, y, color); // Top edge
    for(uint32_t i = x; i < x + width; i++)
        put_pixel(i, y + height - 1, color); // Bottom edge
    for(uint32_t j = y; j < y + height; j++)
        put_pixel(x, j, color); // Left edge
    for(uint32_t j = y; j < y + height; j++)
        put_pixel(x + width - 1, j, color); // Right edge
}

void vbe_fill_rect(uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t color)
{
    for (uint32_t j = 0; j < height; j++)
    {
        for (uint32_t i = 0; i < width; i++)
            put_pixel(x + i, y + j, color);
    }
}

uint32_t vbe_get_width(void)
{
    return vbe_info->width;
}

uint32_t vbe_get_height(void)
{
    return vbe_info->height;
}

void vbe_clear_screen(uint32_t color)
{
    uint32_t width = vbe_get_width();
    uint32_t height = vbe_get_height();
    vbe_fill_rect(0, 0, width, height, color);
}

void vbe_print_char(uint32_t x, uint32_t y, char c, uint32_t fg, uint32_t bg)
{
    for (uint32_t row = 0; row < FONT_HEIGHT; row++)
    {
        uint8_t row_data = font[(uint8_t)c][row];
        for (uint32_t col = 0; col < FONT_WIDTH; col++)
        {
            uint32_t pixel_color = (row_data & (1 << (7 - col))) ? fg : bg;
            put_pixel(x + col, y + row, pixel_color);
        }
    }
}

void vbe_print_string(uint32_t x, uint32_t y, const char* str, uint32_t fg, uint32_t bg)
{
    while (*str)
    {
        vbe_print_char(x, y, *str, fg, bg);
        x += FONT_WIDTH;

        // Check for line wrap
        if (x + FONT_WIDTH > vbe_get_width())
        {
            x = 0;
            y += FONT_HEIGHT;
        }
        str++;
    }
}