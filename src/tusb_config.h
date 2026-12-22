#pragma once

// Port 0: the native USB controller, device side (Xbox)
#define CFG_TUSB_RHPORT0_MODE (OPT_MODE_DEVICE | OPT_MODE_FULL_SPEED)
// Port 1: Pico-PIO-USB, host side (keyboards and mice)
#define CFG_TUSB_RHPORT1_MODE (OPT_MODE_HOST | OPT_MODE_FULL_SPEED)
#define CFG_TUH_RPI_PIO_USB 1

#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN __attribute__((aligned(4)))

// Device
#define CFG_TUD_ENDPOINT0_SIZE 64
#define CFG_TUD_HID 2
#define CFG_TUD_HID_EP_BUFSIZE 16

// Host
#define CFG_TUH_HUB 2 // many 7-port hubs are two hubs in one
#define CFG_TUH_DEVICE_MAX 8
#define CFG_TUH_HID 16 // interfaces, over all devices
#define CFG_TUH_HID_EPIN_BUFSIZE 64
#define CFG_TUH_HID_EPOUT_BUFSIZE 64
#define CFG_TUH_ENUMERATION_BUFSIZE 1024 // must hold the largest report descriptor

// Leave devices in report protocol, their default after a reset. TinyUSB would
// otherwise switch them to boot protocol, which cuts the mouse to 8-bit axes.
#define CFG_TUH_HID_SET_PROTOCOL_ON_ENUM 0
