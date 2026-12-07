# frank-dev — a C workstation: commander, IDE and on-board TinyCC
# SPDX-License-Identifier: GPL-3.0-or-later
#
# ./build.sh BOARD   (BOARD: M2; FRANK_SDK may point at another frank-sdk)
cmake_minimum_required(VERSION 3.19)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)   # build-*/compile_commands.json, for clangd (.clangd)

set(FRANK_BOARD "M2" CACHE STRING "Board: M2")
if(NOT FRANK_SDK)
    set(FRANK_SDK ${CMAKE_CURRENT_LIST_DIR}/frank-sdk)
endif()
include(${FRANK_SDK}/cmake/board.cmake)
include(${FRANK_SDK_DIR}/pico_sdk_import.cmake)

project(frank_dev C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
pico_sdk_init()

set(FRANK_USB_MSC ON)       # a USB stick on the host port is drive D: (frank-sdk usb_msc.c)
add_subdirectory(${FRANK_SDK_DIR} frank-sdk)

file(READ ${CMAKE_CURRENT_LIST_DIR}/version.txt FW_VERSION)
string(STRIP "${FW_VERSION}" FW_VERSION)

include(${CMAKE_CURRENT_LIST_DIR}/sources.cmake)
add_executable(frank_dev ${FRANK_DEV_SOURCES})
target_include_directories(frank_dev PRIVATE src src/cc third_party/lua)
target_compile_definitions(frank_dev PRIVATE FW_NAME="frank-dev" FW_VERSION="${FW_VERSION}")
target_link_libraries(frank_dev frank_video frank_audio frank_storage frank_input frank_rtc
    hardware_i2c hardware_pwm)

# TinyCC (third_party/tcc: pico-mm's core/tcc, LGPL): a library of its own,
# compiled without the firmware's headers; tcc.c includes libtcc.c and the
# rest (ONE_SOURCE). src/cc/tcc_frank.c is its host (src/cc/tcc_host.h).
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_library(frankdev_tcc STATIC third_party/tcc/tcc.c)
target_include_directories(frankdev_tcc PRIVATE third_party/tcc src/cc)
target_compile_definitions(frankdev_tcc PRIVATE NO_SEMAPHORE_H=1 TCC_IS_NATIVE=1)
target_compile_options(frankdev_tcc PRIVATE -O2 -w)
# the headers compiled programs see, built into the firmware ("rom:/include")
file(GLOB_RECURSE CC_ROM_HEADERS CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/src/cc/include/*.h)
set(CC_ROM_C ${CMAKE_CURRENT_BINARY_DIR}/cc_rom_headers.c)
add_custom_command(OUTPUT ${CC_ROM_C}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_LIST_DIR}/tools/mkrom.py ${CMAKE_CURRENT_LIST_DIR}/src/cc/include ${CC_ROM_C}
    DEPENDS ${CC_ROM_HEADERS} ${CMAKE_CURRENT_LIST_DIR}/tools/mkrom.py
    COMMENT "Embedding the C headers for programs"
    VERBATIM)
target_sources(frank_dev PRIVATE ${CC_ROM_C})
target_link_libraries(frank_dev frankdev_tcc)
add_library(frankdev_lua STATIC ${FRANK_DEV_LUA_SOURCES})
target_include_directories(frankdev_lua PRIVATE third_party/lua src)
target_compile_options(frankdev_lua PRIVATE -O2 "$<$<COMPILE_LANGUAGE:C>:${FRANK_DEV_LUA_FLAGS}>")
target_link_libraries(frank_dev frankdev_lua)
# newlib's printf, not the SDK's small one: programs print with it (%g, %e, widths as C has them)
pico_set_printf_implementation(frank_dev compiler)
# -Wall on our own sources only
set_source_files_properties(${FRANK_DEV_SOURCES} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wno-unused-parameter")
frank_firmware(frank_dev NAME frank-dev)
# a launcher: frank-dev in the top 2 MB of the flash, a UF2 run from the card
# (frank/launch.h) written under it
frank_linker_script(frank_dev LAUNCHER_KB 2048)
