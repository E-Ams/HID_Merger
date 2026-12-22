cmake_minimum_required(VERSION 3.13)

option(DEBUG "Log to UART on GPIO4 at 115200 baud" OFF)

set(PICO_BOARD pico CACHE STRING "Board type")
set(PICO_TINYUSB_PATH ${CMAKE_CURRENT_LIST_DIR}/lib/tinyusb)
set(PICO_PIO_USB_PATH ${CMAKE_CURRENT_LIST_DIR}/lib/Pico-PIO-USB)

foreach(library ${PICO_TINYUSB_PATH}/src/tusb.c ${PICO_PIO_USB_PATH}/src/pio_usb.c)
    if(NOT EXISTS ${library})
        message(FATAL_ERROR "${library} is missing. Run: git submodule update --init")
    endif()
endforeach()

include(pico_sdk_import.cmake)

project(hid_merger C CXX ASM)
set(CMAKE_C_STANDARD 11)

pico_sdk_init()

add_executable(hid_merger
    src/main.c
    src/hid_parser.c
    src/merge.c
    src/output.c
    src/usb_descriptors.c
    src/usb_device.c
    src/usb_host.c
)

target_include_directories(hid_merger PRIVATE src)

target_link_libraries(hid_merger PRIVATE
    pico_stdlib
    pico_multicore
    pico_unique_id
    tinyusb_device
    tinyusb_host
    tinyusb_pico_pio_usb
)

target_compile_definitions(hid_merger PRIVATE PICO_CORE1_STACK_SIZE=0x1000)

set_source_files_properties(
    src/main.c src/hid_parser.c src/merge.c src/output.c
    src/usb_descriptors.c src/usb_device.c src/usb_host.c
    PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra"
)

# Run from RAM: waiting for flash would disturb the PIO USB timing.
pico_set_binary_type(hid_merger copy_to_ram)

# Never a USB serial port: the Xbox should only see a keyboard and a mouse.
pico_enable_stdio_usb(hid_merger 0)
if(DEBUG)
    pico_enable_stdio_uart(hid_merger 1)
    target_compile_definitions(hid_merger PRIVATE HID_MERGER_DEBUG)
else()
    pico_enable_stdio_uart(hid_merger 0)
endif()

pico_add_extra_outputs(hid_merger)
