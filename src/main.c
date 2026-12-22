#include "hardware/clocks.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"

#include "board_config.h"
#include "debug_log.h"
#include "merge.h"
#include "output.h"
#include "usb_device.h"
#include "usb_host.h"

#ifdef HID_MERGER_DEBUG
#include "pico/stdio_uart.h"
#endif

static void core1_main(void) {
    usb_host_init();
    while (true) {
        usb_host_task();
    }
}

int main(void) {
    set_sys_clock_khz(SYS_CLOCK_KHZ, true);

#ifdef HID_MERGER_DEBUG
    // Not stdio_init_all(): its default pins are the USB host pins.
    stdio_uart_init_full(DEBUG_UART, DEBUG_UART_BAUD, DEBUG_UART_TX_PIN, -1);
#endif
    LOG("\nHID Merger started\n");

    output_init();
    merge_init();
    usb_device_init();
    multicore_launch_core1(core1_main);

    while (true) {
        usb_device_task();
    }
}
