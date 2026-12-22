// Host side: reads all keyboards and mice through Pico-PIO-USB. Both functions
// must be called on core 1, so that the PIO USB frame timer runs there too.
#pragma once

void usb_host_init(void);
void usb_host_task(void);
