# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD pico2_w CACHE STRING "Board type")
if(NOT PICO_SDK_PATH)
    set(PICO_SDK_PATH $ENV{PICO_SDK_PATH})
endif()
if(NOT PICO_SDK_PATH)
    message(FATAL_ERROR "Set PICO_SDK_PATH to a Pico SDK checkout")
endif()
include(${PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(obdcraft_pico C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

set(OBDCRAFT_VERSION "0.0.1" CACHE STRING "Firmware version")

add_executable(obdcraft-pico src/main.c src/canbus.c can/frame.c)
pico_generate_pio_header(obdcraft-pico ${CMAKE_CURRENT_LIST_DIR}/can/can.pio)
target_include_directories(obdcraft-pico PRIVATE src can)
target_compile_definitions(obdcraft-pico PRIVATE
    OBDCRAFT_VERSION="${OBDCRAFT_VERSION}"
    OBDCRAFT_TARGET="${PICO_BOARD}"
    USBD_MANUFACTURER="Hardcraft"
    USBD_PRODUCT="ObdCraft"
    PICO_STDIO_DEFAULT_CRLF=0
)
target_compile_options(obdcraft-pico PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_link_libraries(obdcraft-pico pico_stdlib pico_multicore hardware_pio hardware_watchdog)
# Everything runs from RAM: a fetch from flash can take longer than a bit lasts, and the receive loop would fall behind
pico_set_binary_type(obdcraft-pico copy_to_ram)
pico_enable_stdio_usb(obdcraft-pico 1)
pico_enable_stdio_uart(obdcraft-pico 0)
pico_add_extra_outputs(obdcraft-pico)
