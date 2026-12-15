# PicoMarket for the ClockworkPi PicoCalc (Raspberry Pi Pico 2 / Pico 2 W).
#   mkdir build && cd build
#   cmake .. -DPICO_SDK_PATH=/path/to/pico-sdk
#   make -j            -> build/picomarket.uf2
cmake_minimum_required(VERSION 3.13)

if(NOT DEFINED PICO_BOARD)
  set(PICO_BOARD pico2)
endif()

include(pico_sdk_import.cmake)
project(picomarket C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

file(GLOB GAME_SRC ${CMAKE_CURRENT_LIST_DIR}/src/*.c)
add_executable(picomarket ${GAME_SRC} platform/picocalc/main.c)
target_include_directories(picomarket PRIVATE src)
target_compile_options(picomarket PRIVATE -O2 -Wall -Wno-unused-parameter -Wno-format-truncation)
target_link_libraries(picomarket pico_stdlib pico_flash hardware_spi hardware_i2c hardware_flash)
pico_enable_stdio_usb(picomarket 0)
pico_enable_stdio_uart(picomarket 0)
pico_add_extra_outputs(picomarket)
