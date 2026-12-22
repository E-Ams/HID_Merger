// Clock and pins
#pragma once

// PIO USB needs a multiple of 12 MHz.
#define SYS_CLOCK_KHZ 120000

// USB host input: D+ on this pin, D- on the next one.
#define PIO_USB_DP_PIN 0

// Debug log output (only with -DDEBUG=ON)
#define DEBUG_UART uart1
#define DEBUG_UART_TX_PIN 4
#define DEBUG_UART_BAUD 115200
