cmake_minimum_required(VERSION 3.13)

include(pico_sdk_import.cmake)

project(f2mc16_dumper C CXX ASM)
set(CMAKE_C_STANDARD 11)

pico_sdk_init()

add_executable(f2mc16_dumper main.c)
target_link_libraries(f2mc16_dumper pico_stdlib pico_multicore)
pico_enable_stdio_usb(f2mc16_dumper 1)
pico_enable_stdio_uart(f2mc16_dumper 0)
pico_add_extra_outputs(f2mc16_dumper)
