# frank-dev — a programming workstation: commander, IDE, on-board TinyCC and the languages on the card
# SPDX-License-Identifier: GPL-3.0-or-later
#
# ./build.sh BOARD   (BOARD: M2; FRANK_SDK may point at another frank-sdk)
cmake_minimum_required(VERSION 3.19)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)   # build-*/compile_commands.json, for clangd (.clangd)

set(FRANK_BOARD "M2" CACHE STRING "Board: M2, M1, NA, Z0, FZ, FN, OL")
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
target_include_directories(frank_dev PRIVATE src src/cc third_party/lua third_party/picomite/loader third_party/media third_party/cjson third_party/regex)
target_compile_definitions(frank_dev PRIVATE FW_NAME="frank-dev" FW_VERSION="${FW_VERSION}")
# HDMI through PIO (build.sh -pio, frank-sdk's FRANK_HDMI_BACKEND): src/video/vid.c's other back-end
# VGA (build.sh -vga: third_party/vga_pio, frank-sdk's of before): the same, no HDMI sound
if(FRANK_VIDEO_OUT STREQUAL "vga")
    target_compile_definitions(frank_dev PRIVATE FRANKDEV_VIDEO_VGA=1)
elseif(FRANK_HDMI_BACKEND STREQUAL "pio")
    target_compile_definitions(frank_dev PRIVATE FRANKDEV_VIDEO_PIO=1)
endif()
if(FRANK_VIDEO_OUT STREQUAL "vga")
    target_sources(frank_video INTERFACE ${CMAKE_CURRENT_LIST_DIR}/third_party/vga_pio/vga_pio.c)
    target_include_directories(frank_video INTERFACE ${CMAKE_CURRENT_LIST_DIR}/third_party/vga_pio ${FRANK_SDK_DIR}/drivers/video)
endif()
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
add_library(frankdev_libs STATIC ${FRANK_DEV_LIB_SOURCES})
target_include_directories(frankdev_libs PRIVATE third_party/media third_party/cjson third_party/regex)
target_compile_options(frankdev_libs PRIVATE -Os -w)
target_link_libraries(frank_dev frankdev_libs)
add_library(frankdev_lua STATIC ${FRANK_DEV_LUA_SOURCES})
target_include_directories(frankdev_lua PRIVATE third_party/lua src)
target_compile_options(frankdev_lua PRIVATE -O2 "$<$<COMPILE_LANGUAGE:C>:${FRANK_DEV_LUA_FLAGS}>")
target_link_libraries(frank_dev frankdev_lua)
# newlib's printf, not the SDK's small one: programs print with it (%g, %e, widths as C has them)
pico_set_printf_implementation(frank_dev compiler)
# -Wall on our own sources only
set_source_files_properties(${FRANK_DEV_SOURCES} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wno-unused-parameter")
# the big single-header decoders in them (stb_image, dr_mp3...): small rather than fast
set_source_files_properties(src/media/image.c src/media/music.c PROPERTIES COMPILE_OPTIONS "-Os;-Wall;-Wno-unused-parameter;-Wno-unused-function")
frank_firmware(frank_dev NAME frank-dev)
# a launcher: frank-dev in the top 2 MB of the flash, a UF2 run from the card
# (frank/launch.h) written under it
frank_linker_script(frank_dev LAUNCHER_KB 2048)

# the players (src/player): the firmwares a program made on the board becomes
# (uf2 x.c, uf2 x.lua). frank-dev's run time without the commander, the IDE
# and gcc: the C player with TinyCC as the loader, the Lua player with Lua
# 5.4 and no TinyCC. Their images are carried in frank-dev's flash, deflated
# (tools/mkplayer.py, src/player/player_blob.S); their own outputs go to
# player/, out of the way of flash.sh's *.uf2.
set(FRANK_PLAYER_BASE ${FRANK_DEV_SOURCES})
list(FILTER FRANK_PLAYER_BASE EXCLUDE REGEX "^src/(main\\.c|cmdr/|ide/|lua/|app/|media/|player/(uf2|inflate)\\.c|sys/welcome\\.c|cc/gcc295\\.c|cc/fkas\\.c)")
set_source_files_properties(src/player/player.c PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wno-unused-parameter")
function(frank_dev_player target name bin)
    add_executable(${target} ${FRANK_PLAYER_BASE} src/player/player.c ${ARGN})
    target_include_directories(${target} PRIVATE src src/cc third_party/lua third_party/cjson third_party/regex)
    target_compile_definitions(${target} PRIVATE FW_NAME="${name}" FW_VERSION="${FW_VERSION}" FRANK_PLAYER=1)
    if(FRANK_VIDEO_OUT STREQUAL "vga")
        target_compile_definitions(${target} PRIVATE FRANKDEV_VIDEO_VGA=1)
    elseif(FRANK_HDMI_BACKEND STREQUAL "pio")
        target_compile_definitions(${target} PRIVATE FRANKDEV_VIDEO_PIO=1)
    endif()
    target_link_libraries(${target} frank_video frank_audio frank_storage frank_input frank_rtc hardware_i2c hardware_pwm
        frankdev_libs)
    pico_set_printf_implementation(${target} compiler)
    set_target_properties(${target} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/player
        ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/player)
    frank_firmware(${target} NAME ${name})
    add_custom_command(OUTPUT ${bin} ${bin}.z
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_LIST_DIR}/tools/mkplayer.py ${CMAKE_OBJCOPY} ${CMAKE_NM}
            $<TARGET_FILE:${target}> ${bin}
        DEPENDS ${target} ${CMAKE_CURRENT_LIST_DIR}/tools/mkplayer.py
        VERBATIM)
endfunction()
set(PLAYER_C_BIN ${CMAKE_CURRENT_BINARY_DIR}/player/player-c.bin)
set(PLAYER_LUA_BIN ${CMAKE_CURRENT_BINARY_DIR}/player/player-lua.bin)
frank_dev_player(frank_player frank-player ${PLAYER_C_BIN} ${CC_ROM_C})
target_link_libraries(frank_player frankdev_tcc)
frank_dev_player(frank_player_lua frank-player-lua ${PLAYER_LUA_BIN} src/lua/lua_run.c src/lua/lfk.c)
target_compile_definitions(frank_player_lua PRIVATE FRANK_PLAYER_LUA=1)
target_link_libraries(frank_player_lua frankdev_lua)
target_sources(frank_dev PRIVATE src/player/player_blob.S)
set_source_files_properties(src/player/player_blob.S PROPERTIES
    OBJECT_DEPENDS "${PLAYER_C_BIN}.z;${PLAYER_LUA_BIN}.z"
    COMPILE_DEFINITIONS "PLAYER_C_Z=\"${PLAYER_C_BIN}.z\";PLAYER_LUA_Z=\"${PLAYER_LUA_BIN}.z\"")
