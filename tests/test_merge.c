#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "descriptors.h"
#include "hid_parser.h"
#include "merge.h"
#include "output.h"

#define CHECK(condition)                                                     \
    do {                                                                     \
        if (!(condition)) {                                                  \
            printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition);    \
            exit(1);                                                         \
        }                                                                    \
    } while (0)

#define MOUNT(dev, itf, desc) merge_mount(dev, itf, desc, sizeof(desc))
#define REPORT(dev, itf, ...)                              \
    do {                                                   \
        const uint8_t bytes[] = { __VA_ARGS__ };           \
        merge_report(dev, itf, bytes, sizeof(bytes));      \
    } while (0)

enum { A = 0x04, B, C, D, E, F, G, H, W = 0x1A };
enum { KEYBOARD = 1, RECEIVER = 2, NKRO = 3 };

static void setup(void) {
    output_init();
    merge_init();
    CHECK(MOUNT(KEYBOARD, 0, desc_vantar_keyboard));
    CHECK(MOUNT(RECEIVER, 1, desc_receiver_keyboard));
    CHECK(MOUNT(RECEIVER, 2, desc_receiver_mouse));
    CHECK(!MOUNT(RECEIVER, 3, desc_receiver_vendor));
}

static void expect_keys(uint8_t modifiers, const uint8_t keys[6]) {
    keyboard_report_t r;
    CHECK(output_pop_keyboard(&r));
    CHECK(r.modifiers == modifiers);
    CHECK(r.reserved == 0);
    CHECK(memcmp(r.keys, keys, 6) == 0);
}
#define EXPECT_KEYS(modifiers, ...) expect_keys(modifiers, (const uint8_t[6]) { __VA_ARGS__ })

static void expect_no_keys_report(void) {
    keyboard_report_t r;
    CHECK(!output_pop_keyboard(&r));
}

static void expect_mouse_limit(int limit, int buttons, int x, int y, int wheel, int pan) {
    mouse_report_t r;
    CHECK(output_pop_mouse(&r, (int16_t) limit));
    CHECK(r.buttons == buttons && r.x == x && r.y == y && r.wheel == wheel && r.pan == pan);
}
#define EXPECT_MOUSE(...) expect_mouse_limit(32767, __VA_ARGS__)

static void expect_no_mouse_report(void) {
    mouse_report_t r;
    CHECK(!output_pop_mouse(&r, 32767));
}

// The reason this project exists: W on the keyboard + E from the mouse.
static void test_w_and_mouse_e_are_held_together(void) {
    setup();
    REPORT(KEYBOARD, 0, 0, 0, W, 0, 0, 0, 0, 0);
    EXPECT_KEYS(0, W);
    REPORT(RECEIVER, 1, 0, 0, E, 0, 0, 0, 0, 0);
    EXPECT_KEYS(0, W, E);
    REPORT(RECEIVER, 1, 0, 0, 0, 0, 0, 0, 0, 0);
    EXPECT_KEYS(0, W);
    expect_no_keys_report();
}

static void test_same_key_and_modifiers_on_two_keyboards(void) {
    setup();
    REPORT(KEYBOARD, 0, 0x02, 0, E, 0, 0, 0, 0, 0);
    EXPECT_KEYS(0x02, E);
    REPORT(RECEIVER, 1, 0x01, 0, E, 0, 0, 0, 0, 0);
    EXPECT_KEYS(0x03, E);
    REPORT(KEYBOARD, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    EXPECT_KEYS(0x01, E);
    REPORT(RECEIVER, 1, 0, 0, 0, 0, 0, 0, 0, 0);
    EXPECT_KEYS(0, 0);
}

static void test_more_than_six_keys(void) {
    setup();
    REPORT(KEYBOARD, 0, 0, 0, A, B, C, D, E, F);
    EXPECT_KEYS(0, A, B, C, D, E, F);
    REPORT(RECEIVER, 1, 0, 0, W, 0, 0, 0, 0, 0);
    EXPECT_KEYS(0, B, C, D, E, F, W);
    REPORT(KEYBOARD, 0, 0, 0, A, B, D, E, F, 0); // C up: A comes back
    EXPECT_KEYS(0, A, B, D, E, F, W);
}

static void test_rollover_error_keeps_last_keys(void) {
    setup();
    REPORT(KEYBOARD, 0, 0, 0, A, B, 0, 0, 0, 0);
    EXPECT_KEYS(0, A, B);
    REPORT(KEYBOARD, 0, 0, 0, 1, 1, 1, 1, 1, 1);
    expect_no_keys_report();
}

static void test_disconnect_releases_only_that_device(void) {
    setup();
    REPORT(KEYBOARD, 0, 0, 0, W, 0, 0, 0, 0, 0);
    REPORT(RECEIVER, 1, 0x04, 0, E, 0, 0, 0, 0, 0);
    REPORT(RECEIVER, 2, 2, 0x01, 0, 0, 0, 0, 0, 0, 0);
    EXPECT_KEYS(0, W);
    EXPECT_KEYS(0x04, W, E);
    EXPECT_MOUSE(1, 0, 0, 0, 0);
    merge_unmount(RECEIVER, 1);
    merge_unmount(RECEIVER, 2);
    EXPECT_KEYS(0, W);
    EXPECT_MOUSE(0, 0, 0, 0, 0);
    expect_no_keys_report();
    expect_no_mouse_report();
}

static void test_keys_spread_over_report_ids(void) {
    setup();
    CHECK(MOUNT(NKRO, 4, desc_vantar_nkro));
    REPORT(NKRO, 4, 4, 0x02, 0x10, 0, 0, 0, 0, 0); // Shift + usage 4 (A)
    EXPECT_KEYS(0x02, A);
    REPORT(NKRO, 4, 5, 0x01, 0, 0, 0, 0, 0, 0); // usage 0x30; A stays held
    EXPECT_KEYS(0x02, A, 0x30);
    REPORT(NKRO, 4, 6, 0, 0, 0, 0, 0, 0, 0x80); // usage 0x9F
    EXPECT_KEYS(0x02, A, 0x30, 0x9F);
    REPORT(NKRO, 4, 1, 0xE9, 0); // consumer key: ignored
    expect_no_keys_report();
    REPORT(NKRO, 4, 4, 0, 0, 0, 0, 0, 0, 0);
    EXPECT_KEYS(0, 0x30, 0x9F);
}

static void test_mouse_layout_and_signs(void) {
    setup();
    // ID, 16 buttons, X = -300, Y = 1000, wheel = -1, pan = 2
    REPORT(RECEIVER, 2, 2, 0x11, 0, 0xD4, 0xFE, 0xE8, 0x03, 0xFF, 2);
    EXPECT_MOUSE(0x11, -300, 1000, -1, 2);
    REPORT(RECEIVER, 2, 2, 0x31, 0x01, 0, 0, 0, 0, 0, 0); // buttons 6 and 9: ignored
    expect_no_mouse_report();
}

static void test_mouse_accumulates_and_carries_excess(void) {
    setup();
    for (int i = 0; i < 3; i++) {
        REPORT(RECEIVER, 2, 2, 0, 0, 0xFF, 0x7F, 0x9C, 0xFF, 100, 0); // 32767, -100, 100
    }
    EXPECT_MOUSE(0, 32767, -300, 127, 0);
    EXPECT_MOUSE(0, 32767, 0, 127, 0);
    EXPECT_MOUSE(0, 32767, 0, 46, 0);
    expect_no_mouse_report();
    REPORT(RECEIVER, 2, 2, 0, 0, 200, 0, 0, 0, 0, 0);
    expect_mouse_limit(127, 0, 127, 0, 0, 0); // boot protocol
    expect_mouse_limit(127, 0, 73, 0, 0, 0);
}

static void test_fast_taps_are_not_lost(void) {
    setup();
    REPORT(RECEIVER, 1, 0, 0, E, 0, 0, 0, 0, 0);
    REPORT(RECEIVER, 1, 0, 0, 0, 0, 0, 0, 0, 0);
    EXPECT_KEYS(0, E);
    EXPECT_KEYS(0, 0);
    REPORT(RECEIVER, 2, 2, 1, 0, 5, 0, 0, 0, 0, 0);
    REPORT(RECEIVER, 2, 2, 0, 0, 5, 0, 0, 0, 0, 0);
    EXPECT_MOUSE(1, 5, 0, 0, 0);
    EXPECT_MOUSE(0, 5, 0, 0, 0);
}

static void test_full_queue_ends_in_the_final_state(void) {
    setup();
    for (int i = 0; i < 100; i++) {
        REPORT(RECEIVER, 1, 0, 0, E, 0, 0, 0, 0, 0);
        REPORT(RECEIVER, 1, 0, 0, 0, 0, 0, 0, 0, 0);
        REPORT(RECEIVER, 2, 2, 1, 0, 1, 0, 0, 0, 0, 0);
        REPORT(RECEIVER, 2, 2, 0, 0, 1, 0, 0, 0, 0, 0);
    }
    keyboard_report_t k, last_k = { .keys = { 0xFF } };
    while (output_pop_keyboard(&k)) {
        last_k = k;
    }
    CHECK(last_k.keys[0] == 0);
    mouse_report_t m, last_m = { .buttons = 0xFF };
    int total = 0;
    while (output_pop_mouse(&m, 32767)) {
        last_m = m;
        total += m.x;
    }
    CHECK(last_m.buttons == 0);
    CHECK(total == 200);
}

static void test_resync_sends_only_the_current_state(void) {
    setup();
    REPORT(KEYBOARD, 0, 0, 0, A, 0, 0, 0, 0, 0);
    REPORT(KEYBOARD, 0, 0, 0, W, 0, 0, 0, 0, 0);
    REPORT(RECEIVER, 2, 2, 1, 0, 50, 0, 0, 0, 0, 0);
    output_resync();
    EXPECT_KEYS(0, W);
    expect_no_keys_report();
    EXPECT_MOUSE(1, 0, 0, 0, 0);
    expect_no_mouse_report();
}

static void test_12_bit_axes_without_report_id(void) {
    static const uint8_t desc[] = {
        0x05, 0x01, 0x09, 0x02, 0xA1, 0x01, 0x09, 0x01, 0xA1, 0x00, 0x05, 0x09, 0x19, 0x01, 0x29, 0x08,
        0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02, 0x05, 0x01, 0x09, 0x30, 0x09, 0x31,
        0x16, 0x01, 0xF8, 0x26, 0xFF, 0x07, 0x75, 0x0C, 0x95, 0x02, 0x81, 0x06, 0xC0, 0xC0,
    };
    setup();
    CHECK(MOUNT(NKRO, 4, desc));
    REPORT(NKRO, 4, 0x02, 0xFE, 0x5F, 0x00); // X = -2, Y = 5
    EXPECT_MOUSE(2, -2, 5, 0, 0);
}

// Damaged descriptors and reports must never crash (checked by the sanitizers).
static void test_malformed_input(void) {
    static hid_layout_t layout;
    CHECK(!hid_parse_descriptor(&layout, NULL, 0));
    srand(1);
    for (int round = 0; round < 20000; round++) {
        uint8_t desc[sizeof(desc_vantar_nkro)];
        memcpy(desc, desc_vantar_nkro, sizeof(desc));
        for (int i = 0; i < 6; i++) {
            desc[rand() % sizeof(desc)] = (uint8_t) rand();
        }
        output_init();
        merge_init();
        merge_mount(1, 0, desc, (uint16_t) (rand() % (sizeof(desc) + 1)));
        for (int i = 0; i < 4; i++) {
            uint8_t *report = malloc(64);
            const int len = rand() % 65;
            for (int b = 0; b < 64; b++) {
                report[b] = (uint8_t) rand();
            }
            report[0] = (uint8_t) (rand() % 8);
            merge_report(1, 0, report, (uint16_t) len);
            free(report);
        }
    }
}

int main(void) {
    test_w_and_mouse_e_are_held_together();
    test_same_key_and_modifiers_on_two_keyboards();
    test_more_than_six_keys();
    test_rollover_error_keeps_last_keys();
    test_disconnect_releases_only_that_device();
    test_keys_spread_over_report_ids();
    test_mouse_layout_and_signs();
    test_mouse_accumulates_and_carries_excess();
    test_fast_taps_are_not_lost();
    test_full_queue_ends_in_the_final_state();
    test_resync_sends_only_the_current_state();
    test_12_bit_axes_without_report_id();
    test_malformed_input();
    printf("All tests passed\n");
    return 0;
}
