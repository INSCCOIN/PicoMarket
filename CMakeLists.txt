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
set(PICO_SRC platform/picocalc/main.c platform/picocalc/sd_spi.c platform/picocalc/diskio.c
             third_party/fatfs/ff.c third_party/fatfs/ffunicode.c)
set(PICO_LIBS pico_stdlib hardware_clocks hardware_watchdog hardware_spi hardware_i2c hardware_pwm hardware_vreg)
add_executable(picomarket ${GAME_SRC} ${PICO_SRC})
target_include_directories(picomarket PRIVATE src platform/picocalc third_party/fatfs)
target_compile_options(picomarket PRIVATE -O2 -Wall -Wno-unused-parameter -Wno-format-truncation)
target_link_libraries(picomarket ${PICO_LIBS})
# newlib's printf: saves need exact number formatting (%g with 9-17 digits)
pico_set_printf_implementation(picomarket compiler)
# saving goes save_game -> snprintf(%g) -> FatFs -> SD: give it room
target_compile_definitions(picomarket PRIVATE PICO_STACK_SIZE=0x1000)
pico_enable_stdio_usb(picomarket 0)
pico_enable_stdio_uart(picomarket 0)
# fail the build, not the device, when static RAM squeezes the heap
target_link_options(picomarket PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/platform/picocalc/heap_check.ld)
pico_add_extra_outputs(picomarket)

# Hardware check: blinks the LED, cycles screen colours, echoes key codes.
add_executable(picomarket_diag ${GAME_SRC} ${PICO_SRC})
target_include_directories(picomarket_diag PRIVATE src platform/picocalc third_party/fatfs)
target_compile_definitions(picomarket_diag PRIVATE PICOMARKET_DIAG=1)
target_compile_options(picomarket_diag PRIVATE -O2 -Wno-unused-parameter -Wno-format-truncation -Wno-unused-function)
target_link_libraries(picomarket_diag ${PICO_LIBS})
pico_set_printf_implementation(picomarket_diag compiler)
target_compile_definitions(picomarket_diag PRIVATE PICO_STACK_SIZE=0x1000)
pico_enable_stdio_usb(picomarket_diag 0)
pico_enable_stdio_uart(picomarket_diag 0)
target_link_options(picomarket_diag PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/platform/picocalc/heap_check.ld)
pico_add_extra_outputs(picomarket_diag)
