#include "usb_descriptors.h"

#include <string.h>

#include "pico/unique_id.h"
#include "tusb.h"

#include "output.h"
#include "usb_ids.h"

#define EP_KEYBOARD_IN 0x81
#define EP_MOUSE_IN 0x82
#define EP_SIZE 8
#define POLL_INTERVAL_MS 1
#define MAX_POWER_MA 500 // the hub and its devices are powered through the Pico

enum { STR_LANGUAGE, STR_MANUFACTURER, STR_PRODUCT, STR_SERIAL };

static const tusb_desc_device_t device_descriptor = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = 0,
    .bDeviceSubClass = 0,
    .bDeviceProtocol = 0,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = USB_VID,
    .idProduct = USB_PID,
    .bcdDevice = USB_BCD_DEVICE,
    .iManufacturer = STR_MANUFACTURER,
    .iProduct = STR_PRODUCT,
    .iSerialNumber = STR_SERIAL,
    .bNumConfigurations = 1,
};

static const uint8_t keyboard_report_descriptor[] = {
    TUD_HID_REPORT_DESC_KEYBOARD(),
};

// Must match mouse_report_t
static const uint8_t mouse_report_descriptor[] = {
    HID_USAGE_PAGE(HID_USAGE_PAGE_DESKTOP),
    HID_USAGE(HID_USAGE_DESKTOP_MOUSE),
    HID_COLLECTION(HID_COLLECTION_APPLICATION),
        HID_USAGE(HID_USAGE_DESKTOP_POINTER),
        HID_COLLECTION(HID_COLLECTION_PHYSICAL),
            // 5 buttons + 3 bits of padding
            HID_USAGE_PAGE(HID_USAGE_PAGE_BUTTON),
            HID_USAGE_MIN(1),
            HID_USAGE_MAX(5),
            HID_LOGICAL_MIN(0),
            HID_LOGICAL_MAX(1),
            HID_REPORT_COUNT(5),
            HID_REPORT_SIZE(1),
            HID_INPUT(HID_DATA | HID_VARIABLE | HID_ABSOLUTE),
            HID_REPORT_COUNT(1),
            HID_REPORT_SIZE(3),
            HID_INPUT(HID_CONSTANT),
            // X, Y: 16 bits each
            HID_USAGE_PAGE(HID_USAGE_PAGE_DESKTOP),
            HID_USAGE(HID_USAGE_DESKTOP_X),
            HID_USAGE(HID_USAGE_DESKTOP_Y),
            HID_LOGICAL_MIN_N(-32767, 2),
            HID_LOGICAL_MAX_N(32767, 2),
            HID_REPORT_COUNT(2),
            HID_REPORT_SIZE(16),
            HID_INPUT(HID_DATA | HID_VARIABLE | HID_RELATIVE),
            // Wheel: 8 bits
            HID_USAGE(HID_USAGE_DESKTOP_WHEEL),
            HID_LOGICAL_MIN(-127),
            HID_LOGICAL_MAX(127),
            HID_REPORT_COUNT(1),
            HID_REPORT_SIZE(8),
            HID_INPUT(HID_DATA | HID_VARIABLE | HID_RELATIVE),
            // Horizontal wheel (AC Pan): 8 bits
            HID_USAGE_PAGE(HID_USAGE_PAGE_CONSUMER),
            HID_USAGE_N(HID_USAGE_CONSUMER_AC_PAN, 2),
            HID_LOGICAL_MIN(-127),
            HID_LOGICAL_MAX(127),
            HID_REPORT_COUNT(1),
            HID_REPORT_SIZE(8),
            HID_INPUT(HID_DATA | HID_VARIABLE | HID_RELATIVE),
        HID_COLLECTION_END,
    HID_COLLECTION_END,
};

_Static_assert(sizeof(keyboard_report_t) == 8, "boot keyboard reports are 8 bytes");
_Static_assert(sizeof(mouse_report_t) == 7 && sizeof(mouse_report_t) <= EP_SIZE, "must match the descriptor");

#define CONFIG_LEN (TUD_CONFIG_DESC_LEN + ITF_COUNT * TUD_HID_DESC_LEN)

static const uint8_t configuration_descriptor[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_COUNT, 0, CONFIG_LEN, 0, MAX_POWER_MA),
    TUD_HID_DESCRIPTOR(ITF_KEYBOARD, 0, HID_ITF_PROTOCOL_KEYBOARD, sizeof(keyboard_report_descriptor), EP_KEYBOARD_IN, EP_SIZE, POLL_INTERVAL_MS),
    TUD_HID_DESCRIPTOR(ITF_MOUSE, 0, HID_ITF_PROTOCOL_MOUSE, sizeof(mouse_report_descriptor), EP_MOUSE_IN, EP_SIZE, POLL_INTERVAL_MS),
};

const uint8_t *tud_descriptor_device_cb(void) {
    return (const uint8_t *) &device_descriptor;
}

const uint8_t *tud_descriptor_configuration_cb(uint8_t index) {
    (void) index;
    return configuration_descriptor;
}

const uint8_t *tud_hid_descriptor_report_cb(uint8_t instance) {
    return instance == ITF_KEYBOARD ? keyboard_report_descriptor : mouse_report_descriptor;
}

const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
    (void) langid;
    static uint16_t descriptor[32];
    char serial[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
    const char *text;
    size_t length = 0;

    switch (index) {
        case STR_LANGUAGE:
            descriptor[1] = 0x0409; // English
            length = 1;
            text = "";
            break;
        case STR_MANUFACTURER: text = USB_MANUFACTURER; break;
        case STR_PRODUCT: text = USB_PRODUCT; break;
        case STR_SERIAL:
            pico_get_unique_board_id_string(serial, sizeof(serial));
            text = serial;
            break;
        default: return NULL;
    }
    for (; *text != '\0' && length < TU_ARRAY_SIZE(descriptor) - 1; text++) {
        descriptor[1 + length++] = (uint8_t) *text;
    }
    descriptor[0] = (uint16_t) ((TUSB_DESC_STRING << 8) | (2 * length + 2));
    return descriptor;
}
