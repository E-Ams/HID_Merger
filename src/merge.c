#include "merge.h"

#include <string.h>

#include "hid_parser.h"
#include "output.h"

#define MAX_INTERFACES 16
#define MAX_REPORTS 8 // report IDs with keys or buttons, per interface
#define KEY_WORDS 8   // 256 key codes

#define KEY_ERROR_ROLLOVER 0x01
#define KEY_FIRST 0x04 // lower codes are "no key" and error codes
#define KEY_FIRST_MODIFIER 0xE0
#define KEY_LAST_MODIFIER 0xE7
#define MOUSE_BUTTON_COUNT 5

// Held state is kept per report ID: some keyboards spread their keys over
// several reports, and one report says nothing about the keys of another.
typedef struct {
    bool used;
    uint8_t report_id;
    uint8_t buttons;
    uint32_t keys[KEY_WORDS]; // includes the modifiers (0xE0-0xE7)
} report_state_t;

typedef struct {
    bool used;
    uint8_t dev_addr;
    uint8_t instance;
    hid_layout_t layout;
    report_state_t reports[MAX_REPORTS];
} interface_t;

static interface_t interfaces[MAX_INTERFACES];

// Held keys without modifiers, oldest press first.
static uint8_t press_order[256];
static uint16_t press_count;

static bool key_get(const uint32_t *keys, uint8_t code) {
    return (keys[code / 32] >> (code % 32)) & 1;
}

static void key_set(uint32_t *keys, int32_t code) {
    if (code >= KEY_FIRST && code <= 0xFF) {
        keys[code / 32] |= 1u << (code % 32);
    }
}

static interface_t *find_interface(uint8_t dev_addr, uint8_t instance) {
    for (int i = 0; i < MAX_INTERFACES; i++) {
        interface_t *itf = &interfaces[i];
        if (itf->used && itf->dev_addr == dev_addr && itf->instance == instance) {
            return itf;
        }
    }
    return NULL;
}

static report_state_t *find_report(interface_t *itf, uint8_t report_id) {
    for (int i = 0; i < MAX_REPORTS; i++) {
        report_state_t *state = &itf->reports[i];
        if (!state->used) {
            state->used = true;
            state->report_id = report_id;
            return state;
        }
        if (state->report_id == report_id) {
            return state;
        }
    }
    return NULL;
}

static void update_keyboard(void) {
    uint32_t merged[KEY_WORDS] = { 0 };
    for (int i = 0; i < MAX_INTERFACES; i++) {
        if (!interfaces[i].used) {
            continue;
        }
        for (int r = 0; r < MAX_REPORTS && interfaces[i].reports[r].used; r++) {
            for (int w = 0; w < KEY_WORDS; w++) {
                merged[w] |= interfaces[i].reports[r].keys[w];
            }
        }
    }

    keyboard_report_t report = { 0 };
    report.modifiers = (uint8_t) (merged[KEY_FIRST_MODIFIER / 32] >> (KEY_FIRST_MODIFIER % 32));

    // Keep the keys that are still held in order, then add the new ones.
    uint16_t kept = 0;
    for (uint16_t i = 0; i < press_count; i++) {
        const uint8_t code = press_order[i];
        if (key_get(merged, code)) {
            press_order[kept++] = code;
            merged[code / 32] &= ~(1u << (code % 32));
        }
    }
    press_count = kept;
    for (int code = KEY_FIRST; code <= 0xFF; code++) {
        const bool modifier = code >= KEY_FIRST_MODIFIER && code <= KEY_LAST_MODIFIER;
        if (!modifier && key_get(merged, (uint8_t) code)) {
            press_order[press_count++] = (uint8_t) code;
        }
    }

    // The six most recent presses; older ones return when there is room again.
    const uint16_t first = press_count > 6 ? press_count - 6 : 0;
    for (uint16_t i = first; i < press_count; i++) {
        report.keys[i - first] = press_order[i];
    }
    output_push_keyboard(&report);
}

static void update_mouse(int32_t x, int32_t y, int32_t wheel, int32_t pan) {
    uint8_t buttons = 0;
    for (int i = 0; i < MAX_INTERFACES; i++) {
        if (!interfaces[i].used) {
            continue;
        }
        for (int r = 0; r < MAX_REPORTS && interfaces[i].reports[r].used; r++) {
            buttons |= interfaces[i].reports[r].buttons;
        }
    }
    output_push_mouse(buttons, x, y, wheel, pan);
}

void merge_init(void) {
    memset(interfaces, 0, sizeof(interfaces));
    press_count = 0;
}

bool merge_mount(uint8_t dev_addr, uint8_t instance, const uint8_t *desc, uint16_t len) {
    merge_unmount(dev_addr, instance);
    for (int i = 0; i < MAX_INTERFACES; i++) {
        interface_t *itf = &interfaces[i];
        if (!itf->used) {
            memset(itf, 0, sizeof(*itf));
            if (!hid_parse_descriptor(&itf->layout, desc, len)) {
                return false;
            }
            itf->dev_addr = dev_addr;
            itf->instance = instance;
            itf->used = true;
            return true;
        }
    }
    return false;
}

void merge_unmount(uint8_t dev_addr, uint8_t instance) {
    interface_t *itf = find_interface(dev_addr, instance);
    if (itf != NULL) {
        itf->used = false;
        update_keyboard();
        update_mouse(0, 0, 0, 0);
    }
}

void merge_report(uint8_t dev_addr, uint8_t instance, const uint8_t *report, uint16_t len) {
    interface_t *itf = find_interface(dev_addr, instance);
    if (itf == NULL || len == 0) {
        return;
    }
    uint8_t report_id = 0;
    if (itf->layout.has_report_ids) {
        report_id = *report++;
        len--;
    }

    uint32_t keys[KEY_WORDS] = { 0 };
    uint8_t buttons = 0;
    int32_t x = 0, y = 0, wheel = 0, pan = 0;
    bool has_keys = false, has_buttons = false, has_motion = false, rollover = false;

    for (uint8_t f = 0; f < itf->layout.field_count; f++) {
        const hid_field_t *field = &itf->layout.fields[f];
        if (field->report_id != report_id) {
            continue;
        }
        for (uint16_t i = 0; i < field->count; i++) {
            int32_t value;
            if (!hid_read_element(field, i, report, len, &value)) {
                break; // short report
            }
            switch (field->kind) {
                case HID_FIELD_KEY_BITMAP:
                    has_keys = true;
                    if (value) {
                        key_set(keys, field->usage_min + i);
                    }
                    break;
                case HID_FIELD_KEY_ARRAY:
                    has_keys = true;
                    if (value >= field->logical_min && value <= field->logical_max) {
                        const int32_t code = field->usage_min + (value - field->logical_min);
                        rollover |= code == KEY_ERROR_ROLLOVER;
                        key_set(keys, code);
                    }
                    break;
                case HID_FIELD_MOUSE_BUTTONS: {
                    const int button = field->usage_min + i;
                    has_buttons = true;
                    if (value && button >= 1 && button <= MOUSE_BUTTON_COUNT) {
                        buttons |= (uint8_t) (1u << (button - 1));
                    }
                    break;
                }
                case HID_FIELD_MOUSE_X: x += value; has_motion = true; break;
                case HID_FIELD_MOUSE_Y: y += value; has_motion = true; break;
                case HID_FIELD_MOUSE_WHEEL: wheel += value; has_motion = true; break;
                case HID_FIELD_MOUSE_PAN: pan += value; has_motion = true; break;
                default: break;
            }
        }
    }

    // A keyboard with too many keys down reports an error code instead of its
    // keys; keep its last known keys until it can tell them apart again.
    has_keys = has_keys && !rollover;

    if (has_keys || has_buttons) {
        report_state_t *state = find_report(itf, report_id);
        if (state != NULL) {
            if (has_keys && memcmp(state->keys, keys, sizeof(keys)) != 0) {
                memcpy(state->keys, keys, sizeof(keys));
                update_keyboard();
            }
            if (has_buttons) {
                state->buttons = buttons;
            }
        }
    }
    if (has_buttons || has_motion) {
        update_mouse(x, y, wheel, pan);
    }
}
