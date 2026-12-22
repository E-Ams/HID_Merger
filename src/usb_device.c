#include "usb_device.h"

#include <string.h>

#include "tusb.h"

#include "debug_log.h"
#include "output.h"
#include "usb_descriptors.h"

#define DEVICE_PORT 0

// Boot protocol mouse report: buttons, X, Y
#define BOOT_MOUSE_REPORT_SIZE 3

void usb_device_init(void) {
    const tusb_rhport_init_t init = {
        .role = TUSB_ROLE_DEVICE,
        .speed = TUSB_SPEED_FULL,
    };
    tusb_init(DEVICE_PORT, &init);
}

static void send_keyboard(void) {
    keyboard_report_t report;
    if (!tud_hid_n_ready(ITF_KEYBOARD) || !output_pop_keyboard(&report)) {
        return;
    }
    if (!tud_hid_n_report(ITF_KEYBOARD, 0, &report, sizeof(report))) {
        output_resync(); // never leave a key stuck
    }
}

static void send_mouse(void) {
    if (!tud_hid_n_ready(ITF_MOUSE)) {
        return;
    }
    const bool boot = tud_hid_n_get_protocol(ITF_MOUSE) == HID_PROTOCOL_BOOT;
    mouse_report_t report;
    if (!output_pop_mouse(&report, boot ? 127 : 32767)) {
        return;
    }
    bool sent;
    if (boot) {
        const uint8_t boot_report[BOOT_MOUSE_REPORT_SIZE] = {
            report.buttons & 0x07,
            (uint8_t) report.x,
            (uint8_t) report.y,
        };
        sent = tud_hid_n_report(ITF_MOUSE, 0, boot_report, sizeof(boot_report));
    } else {
        sent = tud_hid_n_report(ITF_MOUSE, 0, &report, sizeof(report));
    }
    if (!sent) {
        output_resync();
    }
}

void usb_device_task(void) {
    tud_task();
    // The Xbox polls each interface every 1 ms, which caps this at 1000 Hz.
    send_keyboard();
    send_mouse();
}

void tud_mount_cb(void) {
    LOG("device: connected\n");
    output_resync();
}

void tud_resume_cb(void) {
    LOG("device: resumed\n");
    output_resync();
}

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type, uint8_t *buffer, uint16_t reqlen) {
    (void) report_id;
    if (report_type != HID_REPORT_TYPE_INPUT) {
        return 0;
    }
    keyboard_report_t keyboard;
    mouse_report_t mouse = { 0 };
    output_current(&keyboard, &mouse.buttons);

    const void *report = instance == ITF_KEYBOARD ? (const void *) &keyboard : (const void *) &mouse;
    uint16_t size = instance == ITF_KEYBOARD ? sizeof(keyboard) : sizeof(mouse);
    if (instance == ITF_MOUSE && tud_hid_n_get_protocol(ITF_MOUSE) == HID_PROTOCOL_BOOT) {
        mouse.buttons &= 0x07;
        size = BOOT_MOUSE_REPORT_SIZE;
    }
    size = tu_min16(size, reqlen);
    memcpy(buffer, report, size);
    return size;
}

// Keyboard LEDs (Caps Lock etc.) are accepted but not passed on.
void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type, const uint8_t *buffer, uint16_t bufsize) {
    (void) instance;
    (void) report_id;
    (void) report_type;
    (void) buffer;
    (void) bufsize;
}
