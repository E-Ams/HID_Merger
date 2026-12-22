# HID Merger

Firmware for a Raspberry Pi Pico H (RP2040) that merges several USB keyboards
and mice into one keyboard and one mouse for an Xbox One S.

On the Xbox, Warframe cancels movement when a Logitech G604 mouse button sends a
keystroke, because the Xbox treats the mouse's keystrokes as a second keyboard
and doesn't combine them with the keys held on the real one. The Pico reads all
input devices and sends one combined report, so a held W and a mouse-sent E
arrive together.

To build and flash it, see [SETUP.md](SETUP.md).

## Wiring

The Pico's own micro USB port goes to the Xbox (or PC). A USB-A female breakout
is the input port:

| USB-A breakout | Pico      | Pin |
|----------------|-----------|-----|
| D+             | GPIO0     | 1   |
| D-             | GPIO1     | 2   |
| GND            | GND       | 38  |
| VBUS           | VBUS (5V) | 40  |

Plug a USB hub into the breakout, and the keyboard and the G604 receiver into
the hub. The hub gets its power from the Xbox through the Pico. Don't use a hub
with its own power supply unless it is known not to feed 5 V back.

Optional debug log (debug build only): connect GPIO4 (pin 6) to the RX pin of a
3.3 V USB serial adapter, and GND to GND. 115200 baud, 8N1.

## How it works

```
keyboard ─┐                 core 1                     core 0
          ├─ hub ─ PIO USB ─ parse ─ merge ─ queues ─ native USB ─ Xbox
receiver ─┘
```

| File                    | Job                                                   |
|-------------------------|-------------------------------------------------------|
| `src/usb_host.c`        | Reads all devices through Pico-PIO-USB (core 1)       |
| `src/hid_parser.c`      | Finds keys, buttons and axes in a report descriptor   |
| `src/merge.c`           | Tracks what each interface holds and merges it        |
| `src/output.c`          | Queues between the cores, protected by a spinlock     |
| `src/usb_device.c`      | Sends the merged reports (core 0)                     |
| `src/usb_descriptors.c` | Describes the keyboard and mouse to the Xbox          |
| `src/usb_ids.h`         | VID, PID and names; change the USB identity here      |
| `src/board_config.h`    | Clock and pins                                        |

### Keyboard

- The output is the union of the keys held on all interfaces, with the modifiers
  OR'd together. A key held on two devices is released when both let go.
- State is kept per interface and per report ID, because some keyboards spread
  their keys over several reports.
- The report holds six keys. With more held, the six most recent presses are
  sent; an older key returns if it is still held when there is room again.
- When a keyboard reports a rollover error, its last known keys are kept.
- Unplugging a device releases everything it was holding.
- Media keys and keyboard LEDs (Caps Lock etc.) are not passed on.

### Mouse

- Buttons are OR'd. Buttons 1 to 5 are passed on, higher ones are ignored.
- Movement and both wheels are summed until the next report. Anything beyond the
  range of one report is carried into the next.

Changes are queued rather than overwritten, so a tap that is shorter than the
Xbox's polling interval still arrives.

### USB interfaces

| Interface | Report                                                                   |
|-----------|--------------------------------------------------------------------------|
| Keyboard  | 8-byte boot keyboard report                                              |
| Mouse     | 7 bytes: 5 buttons, 16-bit X/Y, 8-bit wheel, 8-bit AC Pan                |

Both are polled every 1 ms and use no report IDs. The mouse switches to the
3-byte boot report if the host selects boot protocol.

## Test plan

### 1. On a PC

1. Connect only the Pico. The PC should find "HID Merger" with a keyboard and a
   mouse. On Linux, check with `lsusb -d cafe:4004`.
2. Plug the hub, keyboard and G604 receiver into the breakout.
3. Type on the keyboard and move the mouse. Check all five buttons, the wheel
   and the tilt wheel.
4. Open a key tester website. Hold W on the keyboard and press the G604 button
   mapped to E. **Both must show as held together**, and W must stay held when
   the button is released.
5. Hold W and unplug the keyboard. W must be released.
6. Unplug the hub and plug it back in. Everything must work again.

The G604 button must be mapped to E in the mouse's onboard memory. Mappings that
exist only in the G HUB software don't work without the PC.

### 2. On the Xbox

1. Connect the Pico to the Xbox One S and check that the keyboard and mouse work.
2. In Warframe, hold W and press the G604 button mapped to E. The character must
   keep moving while the action happens.
3. Play for a while and watch for stuck keys, missed keys and mouse stutter.
4. Put the Xbox to sleep, wake it, and check that the input still works.

### If something doesn't work

Flash the debug build (see [SETUP.md](SETUP.md)) and read the log. It shows every
interface that connects and whether the firmware uses it.

- **No device shows up:** check D+/D- (swapped wires are the usual cause) and the
  5 V supply.
- **The receiver works but the keyboard doesn't:** plug the keyboard straight
  into the breakout. If it works there, try another hub. Many keyboards are
  low-speed devices, which are harder to handle behind a hub.
