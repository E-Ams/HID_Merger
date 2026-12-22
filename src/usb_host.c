#include "usb_host.h"

#include "tusb.h"
// Not self-contained: must come after a header that includes <stdint.h>
#include "pio_usb.h"

#include "board_config.h"
#include "debug_log.h"
#include "merge.h"

#define HOST_PORT 1

// Device address of interfaces whose next read could not be started yet, or 0.
static uint8_t retry_dev_addr[CFG_TUH_HID];

static void request_report(uint8_t dev_addr, uint8_t instance) {
    retry_dev_addr[instance] = tuh_hid_receive_report(dev_addr, instance) ? 0 : dev_addr;
}

void usb_host_init(void) {
    pio_usb_configuration_t pio_config = PIO_USB_DEFAULT_CONFIG;
    pio_config.pin_dp = PIO_USB_DP_PIN;
    tuh_configure(HOST_PORT, TUH_CFGID_RPI_PIO_USB_CONFIGURATION, &pio_config);

    const tusb_rhport_init_t init = {
        .role = TUSB_ROLE_HOST,
        .speed = TUSB_SPEED_FULL,
    };
    tusb_init(HOST_PORT, &init);
}

void usb_host_task(void) {
    tuh_task();
    for (uint8_t i = 0; i < CFG_TUH_HID; i++) {
        if (retry_dev_addr[i] != 0) {
            request_report(retry_dev_addr[i], i);
        }
    }
}

void tuh_hid_mount_cb(uint8_t dev_addr, uint8_t instance, const uint8_t *desc, uint16_t len) {
    const bool used = merge_mount(dev_addr, instance, desc, len);
    LOG("host: device %u interface %u connected, %u byte descriptor, %s\n", dev_addr, instance, len, used ? "used" : "ignored");
    (void) used;
    // Read ignored interfaces as well, so their reports can't pile up in the device.
    request_report(dev_addr, instance);
}

void tuh_hid_umount_cb(uint8_t dev_addr, uint8_t instance) {
    LOG("host: device %u interface %u disconnected\n", dev_addr, instance);
    retry_dev_addr[instance] = 0;
    merge_unmount(dev_addr, instance);
}

void tuh_hid_report_received_cb(uint8_t dev_addr, uint8_t instance, const uint8_t *report, uint16_t len) {
    merge_report(dev_addr, instance, report, len);
    request_report(dev_addr, instance);
}
