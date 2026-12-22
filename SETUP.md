# Setup on Arch Linux

## 1. Install the tools

```bash
sudo pacman -S --needed git base-devel cmake ninja python arm-none-eabi-gcc arm-none-eabi-newlib
```

## 2. Install the Pico SDK

```bash
git clone --depth 1 -b 2.3.1 https://github.com/raspberrypi/pico-sdk ~/pico/pico-sdk
```

```bash
export PICO_SDK_PATH=~/pico/pico-sdk
```

Add the `export` line to `~/.zshrc` to keep it for new terminals. The SDK's own
submodules aren't needed.

## 3. Fetch TinyUSB and Pico-PIO-USB

They are git submodules, pinned to TinyUSB 0.21.0 and Pico-PIO-USB 0.7.3. In the
project folder:

```bash
git submodule update --init
```

Don't add `--recursive`: the submodules' own dependencies aren't used.

## 4. Build

```bash
cmake -S . -B build -G Ninja
```

```bash
cmake --build build
```

The result is `build/hid_merger.uf2`. The first build also downloads and builds
`picotool`, which the SDK needs to create the `.uf2` file. The CMake warning
about this is harmless.

For the debug build, which logs to GPIO4 at 115200 baud:

```bash
cmake -S . -B build-debug -G Ninja -DDEBUG=ON
```

```bash
cmake --build build-debug
```

## 5. Flash

1. Unplug the Pico.
2. Hold the BOOTSEL button while plugging its micro USB port into the PC.
3. A drive called `RPI-RP2` appears. Copy `build/hid_merger.uf2` to it.
4. The Pico restarts by itself and runs the firmware.

If your desktop doesn't mount the drive automatically, open it in the file
manager first.

## 6. Run the logic tests (optional)

These test the parser and the merge logic on the PC, without a Pico:

```bash
cmake -S tests -B build-tests -G Ninja
```

```bash
cmake --build build-tests
```

```bash
ctest --test-dir build-tests --output-on-failure
```
