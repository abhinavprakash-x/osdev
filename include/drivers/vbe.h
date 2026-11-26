#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint16_t attributes;
    uint8_t  window_a, window_b;
    uint16_t granularity;
    uint16_t window_size;
    uint16_t segment_a, segment_b;
    uint32_t win_func_ptr;
    uint16_t pitch;         // Offset 16
    uint16_t width;         // Offset 18
    uint16_t height;        // Offset 20
    uint8_t  w_char, y_char, planes, bpp, banks; // bpp is at Offset 25
    uint8_t  memory_model, bank_size, image_pages, reserved0;
    uint8_t  red_mask, red_position;
    uint8_t  green_mask, green_position;
    uint8_t  blue_mask, blue_position;
    uint8_t  reserved_mask, reserved_position;
    uint8_t  direct_color_attributes;
    uint32_t phys_base;     // Offset 40
    uint32_t offscreen_mem_offset;
    uint16_t offscreen_mem_size;
    uint8_t  reserved1[206];
} __attribute__((packed)) vbe_mode_info_t;

void vbe_init(void);
bool vbe_is_ready(void);

void vbe_flush(void);
void vbe_flush_rect(uint32_t x, uint32_t y, uint32_t width, uint32_t height);

void put_pixel(uint32_t x, uint32_t y, uint32_t color);
void vbe_draw_rect(uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t color);
void vbe_fill_rect(uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t color);

uint32_t vbe_get_width(void);
uint32_t vbe_get_height(void);

void vbe_clear_screen(uint32_t color);
void vbe_draw_char(uint32_t x, uint32_t y, char c, uint32_t fg, uint32_t bg);
void vbe_draw_string(uint32_t x, uint32_t y, const char* str, uint32_t fg, uint32_t bg);