// Merged reports on their way from core 1 (input) to core 0 (Xbox). This is
// the only state both cores touch; every function takes a spinlock briefly.
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct __attribute__((packed)) {
    uint8_t modifiers;
    uint8_t reserved;
    uint8_t keys[6];
} keyboard_report_t;

typedef struct __attribute__((packed)) {
    uint8_t buttons;
    int16_t x;
    int16_t y;
    int8_t wheel;
    int8_t pan;
} mouse_report_t;

void output_init(void);

// Core 1: queue the new merged state. Unchanged state is ignored.
void output_push_keyboard(const keyboard_report_t *report);
void output_push_mouse(uint8_t buttons, int32_t x, int32_t y, int32_t wheel, int32_t pan);

// Core 0: take the next report to send. Returns false if there is none.
// X and Y are limited to +/-xy_limit; the excess stays for the next report.
bool output_pop_keyboard(keyboard_report_t *report);
bool output_pop_mouse(mouse_report_t *report, int16_t xy_limit);

// Core 0: forget queued history and send only the current state, for when the
// Xbox (re)connects or a report may have been lost.
void output_resync(void);

// The newest merged state, for GET_REPORT requests.
void output_current(keyboard_report_t *keyboard, uint8_t *mouse_buttons);
