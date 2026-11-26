/*
 * Kernel Entry Point
 * Initializes hardware drivers, sets up interrupts, configures memory 
 * management, and hands control over to the interactive shell.
 */

#include "drivers/keyboard.h"
#include "drivers/pit.h"
#include "interrupts/idt.h"
#include "interrupts/pic.h"
#include "mm/pmm.h"
#include "mm/paging.h"
#include "libc/stdlib.h"
#include "mm/heap.h"
#include "task/task.h"
#include "task/scheduler.h"
#include "cpu/gdt.h"
#include "cpu/tss.h"
#include "drivers/fs.h"
#include "drivers/vbe.h"
#include "gui/console.h"

extern void shell_init(void);
extern void shell_input(char c);

void task_shell(void)
{
    while (1)
    {
        char c = keyboard_get_char();
        if (c != 0) shell_input(c);
        else __asm__ volatile ("hlt");
    }
}

void kmain(void)
{
    clear_screen();
    printf("Bare Minimum OS\n");
    printf("32-bit x86 Operating System\n");
    printf("----------------------------------------\n\n");
    printf("Initializing kernel...\n");

    gdt_init();
    printf("[ OK ] GDT\n");

    tss_init(0xA0000); // Set the initial kernel stack pointer
    printf("[ OK ] TSS\n");
    
    idt_init();
    printf("[ OK ] IDT\n");

    pic_init();
    printf("[ OK ] PIC\n");

    pit_init(100);
    printf("[ OK ] PIT                         100 Hz\n");

    pmm_init();
    printf("[ OK ] Physical Memory Manager\n");

    paging_init();
    printf("[ OK ] Paging\n");

    heap_init();
    printf("[ OK ] Kernel Heap\n");

    vbe_init();
    printf("[ OK ] VBE (VESA BIOS Extensions)\n");

    console_init();
    printf("[ OK ] Console\n");

    scheduler_init();
    printf("[ OK ] Scheduler\n");

    if(fs_init()) printf("[ OK ] Filesystem (BMFS)\n");
    else printf("[WARN] Filesystem not found\n");

    printf("\n----------------------------------------\n");
    printf("Kernel initialization complete.\n");

    // Launch Shell
    task_add(create_task("shell", task_shell));
    shell_init();

    // Enable Interrupts
    __asm__ volatile ("sti");

    vbe_clear_screen(0x000000); // Clear the screen to black
    vbe_fill_rect(100, 100, 200, 100, 0xFF0000); // Draw a red rectangle
    vbe_draw_rect(100, 100, 200, 100, 0x00FF00); // Draw a green border around the rectangle

    uint32_t x = 0, y = 300;
    for(int i = 0; i < 128; i++)
    {
        vbe_draw_char(x, y, (char)i, 0xFFFFFF, 0x000000); // Print characters in white on black
        x += 8;
        if (x + 8 > vbe_get_width())
        {
            x = 0;
            y += 16;   
        }
    }

    x = 20;
    y = 600;
    vbe_draw_string(x, y, "Hello, VBE World!", 0x00ff00, 0x000000);

    x = 800;
    y = 600;
    vbe_draw_string(x, y, "hello \nworld\t!", 0x0000ff, 0x000000);

    while (1)
    {
        __asm__ volatile ("hlt");
    }
}