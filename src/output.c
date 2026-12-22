#include "output.h"

#include <string.h>

#ifdef HID_MERGER_HOST_TEST
#define LOCK()
#define UNLOCK()
#define LOCK_INIT()
#else
#include "pico/critical_section.h"
static critical_section_t lock;
#define LOCK() critical_section_enter_blocking(&lock)
#define UNLOCK() critical_section_exit(&lock)
#define LOCK_INIT() critical_section_init(&lock)
#endif

// States are queued rather than overwritten, so a press and release that both
// happen between two polls of the Xbox still reach it.
#define QUEUE_SIZE 32

typedef struct {
    uint8_t buttons;
    int32_t x, y, wheel, pan;
} mouse_entry_t;

static struct {
    keyboard_report_t queue[QUEUE_SIZE];
    uint8_t head, count;
    keyboard_report_t current;
} keyboard;

static struct {
    mouse_entry_t queue[QUEUE_SIZE];
    uint8_t head, count;
    uint8_t current_buttons;
} mouse;

void output_init(void) {
    LOCK_INIT();
    memset(&keyboard, 0, sizeof(keyboard));
    memset(&mouse, 0, sizeof(mouse));
}

void output_push_keyboard(const keyboard_report_t *report) {
    LOCK();
    if (memcmp(report, &keyboard.current, sizeof(*report)) != 0) {
        keyboard.current = *report;
        if (keyboard.count < QUEUE_SIZE) {
            keyboard.count++;
        } // else overwrite the newest entry, so the final state is always right
        keyboard.queue[(keyboard.head + keyboard.count - 1) % QUEUE_SIZE] = *report;
    }
    UNLOCK();
}

void output_push_mouse(uint8_t buttons, int32_t x, int32_t y, int32_t wheel, int32_t pan) {
    LOCK();
    const bool buttons_changed = buttons != mouse.current_buttons;
    if (buttons_changed || x || y || wheel || pan) {
        // Movement adds up in the newest entry until the buttons change.
        if ((buttons_changed || mouse.count == 0) && mouse.count < QUEUE_SIZE) {
            mouse.count++;
            mouse.queue[(mouse.head + mouse.count - 1) % QUEUE_SIZE] = (mouse_entry_t) { 0 };
        }
        mouse_entry_t *entry = &mouse.queue[(mouse.head + mouse.count - 1) % QUEUE_SIZE];
        entry->buttons = buttons;
        entry->x += x;
        entry->y += y;
        entry->wheel += wheel;
        entry->pan += pan;
        mouse.current_buttons = buttons;
    }
    UNLOCK();
}

bool output_pop_keyboard(keyboard_report_t *report) {
    LOCK();
    const bool available = keyboard.count > 0;
    if (available) {
        *report = keyboard.queue[keyboard.head];
        keyboard.head = (keyboard.head + 1) % QUEUE_SIZE;
        keyboard.count--;
    }
    UNLOCK();
    return available;
}

static int32_t take(int32_t *total, int32_t limit) {
    int32_t part = *total;
    if (part > limit) {
        part = limit;
    } else if (part < -limit) {
        part = -limit;
    }
    *total -= part;
    return part;
}

bool output_pop_mouse(mouse_report_t *report, int16_t xy_limit) {
    LOCK();
    const bool available = mouse.count > 0;
    if (available) {
        mouse_entry_t *entry = &mouse.queue[mouse.head];
        report->buttons = entry->buttons;
        report->x = (int16_t) take(&entry->x, xy_limit);
        report->y = (int16_t) take(&entry->y, xy_limit);
        report->wheel = (int8_t) take(&entry->wheel, 127);
        report->pan = (int8_t) take(&entry->pan, 127);
        if (!entry->x && !entry->y && !entry->wheel && !entry->pan) {
            mouse.head = (mouse.head + 1) % QUEUE_SIZE;
            mouse.count--;
        }
    }
    UNLOCK();
    return available;
}

void output_resync(void) {
    LOCK();
    keyboard.head = 0;
    keyboard.count = 1;
    keyboard.queue[0] = keyboard.current;
    mouse.head = 0;
    mouse.count = 1;
    mouse.queue[0] = (mouse_entry_t) { .buttons = mouse.current_buttons };
    UNLOCK();
}

void output_current(keyboard_report_t *keyboard_report, uint8_t *mouse_buttons) {
    LOCK();
    *keyboard_report = keyboard.current;
    *mouse_buttons = mouse.current_buttons;
    UNLOCK();
}
