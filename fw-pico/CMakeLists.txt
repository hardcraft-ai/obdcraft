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

set(OBDCRAFT_VERSION "0.1.0" CACHE STRING "Firmware version")

# craftcore: the line protocol on USB, TCP and Bluetooth, identity, Wi-Fi settings and firmware update, shared by
# every Hardcraft adapter. Fetched at a pinned commit; -DCRAFTCORE_PATH=/path/to/craftcore uses a local checkout.
set(CRAFTCORE_COMMIT "a319656ee6bac4505a238e9ed0e3e4b7d81f92e3" CACHE STRING "craftcore commit to build against")
if(NOT CRAFTCORE_PATH)
    include(FetchContent)
    FetchContent_Declare(craftcore GIT_REPOSITORY https://github.com/hardcraft-ai/craftcore.git GIT_TAG ${CRAFTCORE_COMMIT})
    FetchContent_MakeAvailable(craftcore)
    set(CRAFTCORE_PATH ${craftcore_SOURCE_DIR})
endif()
include(${CRAFTCORE_PATH}/fw-pico/craftcore.cmake)

add_executable(obdcraft-pico src/main.c src/canbus.c can/frame.c obd/isotp.c obd/obd.c obd/sim.c)
pico_generate_pio_header(obdcraft-pico ${CMAKE_CURRENT_LIST_DIR}/can/can.pio)
target_include_directories(obdcraft-pico PRIVATE src can obd)
target_compile_definitions(obdcraft-pico PRIVATE
    USBD_MANUFACTURER="Hardcraft"
    USBD_PRODUCT="ObdCraft"
    CYW43_HOST_NAME="obdcraft"
    CAN_HOT_SECTION=".time_critical.can"
)
target_compile_options(obdcraft-pico PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_link_libraries(obdcraft-pico pico_multicore hardware_pio hardware_clocks)
craft_firmware(obdcraft-pico VERSION ${OBDCRAFT_VERSION})
