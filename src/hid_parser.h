// Small HID report descriptor parser: finds the keyboard and mouse input
// fields of an interface and where they sit in each report.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define HID_MAX_FIELDS 48

typedef enum {
    HID_FIELD_KEY_BITMAP,     // one bit per key, usage_min = first key
    HID_FIELD_KEY_ARRAY,      // each element holds the code of a held key
    HID_FIELD_MOUSE_BUTTONS,  // one bit per button, usage_min = first button (1-based)
    HID_FIELD_MOUSE_X,
    HID_FIELD_MOUSE_Y,
    HID_FIELD_MOUSE_WHEEL,
    HID_FIELD_MOUSE_PAN,
} hid_field_kind_t;

typedef struct {
    uint8_t kind;        // hid_field_kind_t
    uint8_t report_id;   // 0 when the interface doesn't use report IDs
    uint8_t bit_size;    // size of one element
    uint16_t bit_offset; // from the first byte after the report ID
    uint16_t count;      // number of elements
    uint16_t usage_min;  // usage of the first element (bitmap) or of logical_min (array)
    int32_t logical_min;
    int32_t logical_max;
} hid_field_t;

typedef struct {
    bool has_report_ids;
    bool truncated; // some fields didn't fit in fields[]
    uint8_t field_count;
    hid_field_t fields[HID_MAX_FIELDS];
} hid_layout_t;

// Not reentrant. Returns true if the interface has any keyboard or mouse field.
bool hid_parse_descriptor(hid_layout_t *layout, const uint8_t *desc, uint16_t len);

// Reads one element of a field. data/len exclude the report ID byte. Returns
// false if the report is too short to contain the element. The value is
// sign-extended when the field's logical minimum is negative.
bool hid_read_element(const hid_field_t *field, uint16_t index, const uint8_t *data, uint16_t len, int32_t *value);
