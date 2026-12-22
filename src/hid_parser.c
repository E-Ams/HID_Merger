#include "hid_parser.h"

#include <string.h>

// Item types and tags (HID 1.11, 6.2.2)
enum { TYPE_MAIN = 0, TYPE_GLOBAL = 1, TYPE_LOCAL = 2 };
enum { MAIN_INPUT = 8, MAIN_COLLECTION = 10, MAIN_END_COLLECTION = 12 };
enum {
    GLOBAL_USAGE_PAGE = 0,
    GLOBAL_LOGICAL_MIN = 1,
    GLOBAL_LOGICAL_MAX = 2,
    GLOBAL_REPORT_SIZE = 7,
    GLOBAL_REPORT_ID = 8,
    GLOBAL_REPORT_COUNT = 9,
    GLOBAL_PUSH = 10,
    GLOBAL_POP = 11,
};
enum { LOCAL_USAGE = 0, LOCAL_USAGE_MIN = 1, LOCAL_USAGE_MAX = 2 };

#define INPUT_CONSTANT 0x01
#define INPUT_VARIABLE 0x02
#define INPUT_RELATIVE 0x04

#define PAGE_DESKTOP 0x01
#define PAGE_KEYBOARD 0x07
#define PAGE_BUTTON 0x09
#define PAGE_CONSUMER 0x0C

#define USAGE(page, id) (((uint32_t) (page) << 16) | (id))
#define USAGE_POINTER USAGE(PAGE_DESKTOP, 0x01)
#define USAGE_MOUSE USAGE(PAGE_DESKTOP, 0x02)
#define USAGE_X USAGE(PAGE_DESKTOP, 0x30)
#define USAGE_Y USAGE(PAGE_DESKTOP, 0x31)
#define USAGE_WHEEL USAGE(PAGE_DESKTOP, 0x38)
#define USAGE_AC_PAN USAGE(PAGE_CONSUMER, 0x238)

#define MAX_USAGE_RANGES 32
#define MAX_PUSH_DEPTH 4

typedef struct {
    uint16_t usage_page;
    int32_t logical_min;
    int32_t logical_max;
    uint32_t report_size;
    uint32_t report_count;
    uint8_t report_id;
} globals_t;

typedef struct {
    uint32_t min;
    uint32_t max;
    bool has_page; // 4-byte usage that carries its own usage page
} usage_range_t;

typedef struct {
    globals_t globals;
    globals_t stack[MAX_PUSH_DEPTH];
    uint8_t stack_depth;
    usage_range_t usages[MAX_USAGE_RANGES];
    uint8_t usage_count;
    uint16_t collection_depth;
    uint32_t application; // usage of the top-level collection
    uint32_t bit_offset[256]; // next free bit, per report ID
} parser_t;

static parser_t parser; // too big for the stack

static void add_field(hid_layout_t *layout, hid_field_kind_t kind, uint32_t bit_offset, uint32_t count, uint16_t usage_min) {
    const globals_t *g = &parser.globals;
    if (g->report_size == 0 || g->report_size > 32 || count == 0) {
        return;
    }
    if (layout->field_count >= HID_MAX_FIELDS || bit_offset > UINT16_MAX || count > UINT16_MAX) {
        layout->truncated = true;
        return;
    }
    layout->fields[layout->field_count++] = (hid_field_t) {
        .kind = (uint8_t) kind,
        .report_id = g->report_id,
        .bit_size = (uint8_t) g->report_size,
        .bit_offset = (uint16_t) bit_offset,
        .count = (uint16_t) count,
        .usage_min = usage_min,
        .logical_min = g->logical_min,
        .logical_max = g->logical_max,
    };
}

static void add_variable_range(hid_layout_t *layout, uint32_t first, uint32_t count, uint32_t bit_offset) {
    const uint16_t page = (uint16_t) (first >> 16);
    const uint16_t id = (uint16_t) first;
    const bool is_mouse = parser.application == USAGE_MOUSE || parser.application == USAGE_POINTER;

    if (page == PAGE_KEYBOARD) {
        add_field(layout, HID_FIELD_KEY_BITMAP, bit_offset, count, id);
        return;
    }
    if (!is_mouse) {
        return;
    }
    if (page == PAGE_BUTTON) {
        add_field(layout, HID_FIELD_MOUSE_BUTTONS, bit_offset, count, id);
        return;
    }
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t usage = first + i;
        const uint32_t offset = bit_offset + i * parser.globals.report_size;
        if (usage == USAGE_X) {
            add_field(layout, HID_FIELD_MOUSE_X, offset, 1, 0);
        } else if (usage == USAGE_Y) {
            add_field(layout, HID_FIELD_MOUSE_Y, offset, 1, 0);
        } else if (usage == USAGE_WHEEL) {
            add_field(layout, HID_FIELD_MOUSE_WHEEL, offset, 1, 0);
        } else if (usage == USAGE_AC_PAN) {
            add_field(layout, HID_FIELD_MOUSE_PAN, offset, 1, 0);
        }
    }
}

static void handle_input(hid_layout_t *layout, uint32_t flags) {
    const globals_t *g = &parser.globals;
    uint32_t offset = parser.bit_offset[g->report_id];
    // Real reports are far smaller; the cap keeps malformed sizes from overflowing.
    if (g->report_size > 0xFFFF || g->report_count > 0xFFFF ||
        offset + (uint64_t) g->report_size * g->report_count > 0xFFFFF) {
        layout->truncated = true;
        return;
    }
    parser.bit_offset[g->report_id] = offset + g->report_size * g->report_count;

    if (flags & INPUT_CONSTANT) {
        return; // padding
    }

    // Some keyboards (e.g. Vantar S) declare their modifier bits as an array of
    // 1-bit elements. Taken literally, every 0 bit would mean "Left Ctrl held".
    const bool is_array = !(flags & INPUT_VARIABLE) && g->report_size > 1;

    uint32_t remaining = g->report_count;
    for (uint8_t i = 0; i < parser.usage_count && remaining > 0; i++) {
        const usage_range_t *range = &parser.usages[i];
        const uint32_t first = range->has_page ? range->min : USAGE(g->usage_page, range->min);
        const uint32_t last = range->has_page ? range->max : USAGE(g->usage_page, range->max);
        if (last < first) {
            continue;
        }
        if (is_array) {
            // Array: the first usage range maps the values to key codes.
            if ((first >> 16) == PAGE_KEYBOARD) {
                add_field(layout, HID_FIELD_KEY_ARRAY, offset, g->report_count, (uint16_t) first);
            }
            return;
        }
        uint32_t count = last - first + 1;
        if (count > remaining) {
            count = remaining;
        }
        const bool relative = flags & INPUT_RELATIVE;
        const uint16_t page = (uint16_t) (first >> 16);
        // Absolute X/Y belong to touchscreens and tablets, not mice.
        if (relative || page == PAGE_KEYBOARD || page == PAGE_BUTTON) {
            add_variable_range(layout, first, count, offset);
        }
        offset += count * g->report_size;
        remaining -= count;
    }
}

static void handle_local(uint8_t tag, uint32_t value, uint8_t size) {
    const bool has_page = size == 4;
    if (tag == LOCAL_USAGE || tag == LOCAL_USAGE_MIN) {
        if (parser.usage_count < MAX_USAGE_RANGES) {
            // Merge runs of consecutive usages so they take one field.
            usage_range_t *previous = parser.usage_count ? &parser.usages[parser.usage_count - 1] : NULL;
            if (tag == LOCAL_USAGE && previous && previous->has_page == has_page && previous->max + 1 == value) {
                previous->max = value;
            } else {
                parser.usages[parser.usage_count++] = (usage_range_t) { value, value, has_page };
            }
        }
    } else if (tag == LOCAL_USAGE_MAX && parser.usage_count > 0) {
        parser.usages[parser.usage_count - 1].max = value;
    }
}

static void handle_global(hid_layout_t *layout, uint8_t tag, uint32_t value, int32_t signed_value) {
    globals_t *g = &parser.globals;
    switch (tag) {
        case GLOBAL_USAGE_PAGE: g->usage_page = (uint16_t) value; break;
        case GLOBAL_LOGICAL_MIN: g->logical_min = signed_value; break;
        // Many devices write an unsigned maximum such as 0xFF in one byte.
        case GLOBAL_LOGICAL_MAX: g->logical_max = g->logical_min >= 0 ? (int32_t) value : signed_value; break;
        case GLOBAL_REPORT_SIZE: g->report_size = value; break;
        case GLOBAL_REPORT_COUNT: g->report_count = value; break;
        case GLOBAL_REPORT_ID:
            g->report_id = (uint8_t) value;
            layout->has_report_ids = true;
            break;
        case GLOBAL_PUSH:
            if (parser.stack_depth < MAX_PUSH_DEPTH) {
                parser.stack[parser.stack_depth++] = *g;
            }
            break;
        case GLOBAL_POP:
            if (parser.stack_depth > 0) {
                *g = parser.stack[--parser.stack_depth];
            }
            break;
        default: break;
    }
}

bool hid_parse_descriptor(hid_layout_t *layout, const uint8_t *desc, uint16_t len) {
    memset(layout, 0, sizeof(*layout));
    memset(&parser, 0, sizeof(parser));

    uint16_t pos = 0;
    while (desc != NULL && pos < len) {
        const uint8_t header = desc[pos++];
        if (header == 0xFE) { // long item: size byte, tag byte, data
            if (pos >= len) {
                break;
            }
            pos = (uint16_t) (pos + 2 + desc[pos]);
            continue;
        }
        const uint8_t size = (header & 3) == 3 ? 4 : (header & 3);
        const uint8_t type = (header >> 2) & 3;
        const uint8_t tag = header >> 4;
        if (size > len - pos) {
            break;
        }

        uint32_t value = 0;
        for (uint8_t i = 0; i < size; i++) {
            value |= (uint32_t) desc[pos + i] << (8 * i);
        }
        int32_t signed_value = (int32_t) value;
        if (size == 1) {
            signed_value = (int8_t) value;
        } else if (size == 2) {
            signed_value = (int16_t) value;
        }
        pos = (uint16_t) (pos + size);

        if (type == TYPE_GLOBAL) {
            handle_global(layout, tag, value, signed_value);
        } else if (type == TYPE_LOCAL) {
            handle_local(tag, value, size);
        } else if (type == TYPE_MAIN) {
            if (tag == MAIN_INPUT) {
                handle_input(layout, value);
            } else if (tag == MAIN_COLLECTION) {
                if (parser.collection_depth++ == 0) {
                    const usage_range_t *u = &parser.usages[0];
                    parser.application = parser.usage_count == 0 ? 0
                                         : u->has_page           ? u->min
                                                                 : USAGE(parser.globals.usage_page, u->min);
                }
            } else if (tag == MAIN_END_COLLECTION && parser.collection_depth > 0) {
                parser.collection_depth--;
            }
            parser.usage_count = 0; // local items end at every main item
        }
    }
    return layout->field_count > 0;
}

bool hid_read_element(const hid_field_t *field, uint16_t index, const uint8_t *data, uint16_t len, int32_t *value) {
    const uint32_t offset = field->bit_offset + (uint32_t) index * field->bit_size;
    if (offset + field->bit_size > (uint32_t) len * 8) {
        return false;
    }
    uint64_t raw = 0;
    const uint32_t first = offset / 8;
    const uint32_t last = (offset + field->bit_size - 1) / 8;
    for (uint32_t i = first; i <= last; i++) {
        raw |= (uint64_t) data[i] << (8 * (i - first));
    }
    uint32_t bits = (uint32_t) (raw >> (offset % 8));
    if (field->bit_size < 32) {
        const uint32_t mask = (1u << field->bit_size) - 1;
        bits &= mask;
        if (field->logical_min < 0 && (bits >> (field->bit_size - 1))) {
            bits |= ~mask;
        }
    }
    *value = (int32_t) bits;
    return true;
}
