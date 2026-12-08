# frank-dev on the desktop (SDL2): see host.c.
#   cmake -S host -B build-host && cmake --build build-host
#   build-host/frank_dev_host [-sd DIR] [-scale N]
# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.19)
project(frank_dev_host C)
set(CMAKE_C_STANDARD 11)
get_filename_component(FD "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(SDK "${FD}/frank-sdk")
find_package(SDL2 REQUIRED)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
file(READ "${FD}/version.txt" FW_VERSION)
string(STRIP "${FW_VERSION}" FW_VERSION)

include("${FD}/sources.cmake")
list(TRANSFORM FRANK_DEV_SOURCES PREPEND "${FD}/")
list(TRANSFORM FRANK_DEV_LIB_SOURCES PREPEND "${FD}/")
set_source_files_properties(${FRANK_DEV_LIB_SOURCES} PROPERTIES COMPILE_OPTIONS "-w")

set(INCS
    "${CMAKE_CURRENT_LIST_DIR}/include"     # first: pico/stdlib.h additions
    "${SDK}/host/include" "${SDK}/host"
    "${SDK}/platform/include"
    "${SDK}/drivers/video/include" "${SDK}/drivers/video/hstx"
    "${SDK}/drivers/audio/include" "${SDK}/drivers/input/include" "${SDK}/drivers/rtc/include"
    "${SDK}/drivers/storage/include" "${SDK}/drivers/storage/fatfs"
    "${FD}/src" "${FD}/src/cc" "${FD}/third_party/lua"
    "${FD}/third_party/picomite/loader" "${FD}/third_party/media" "${FD}/third_party/cjson" "${FD}/third_party/regex")

# TinyCC as a cross compiler (Thumb-2 code, no -run on the desktop)
add_library(frankdev_tcc_host STATIC "${FD}/third_party/tcc/tcc.c")
target_include_directories(frankdev_tcc_host PRIVATE "${FD}/third_party/tcc" ${INCS})
target_compile_definitions(frankdev_tcc_host PRIVATE NO_SEMAPHORE_H=1)
target_compile_options(frankdev_tcc_host PRIVATE -O2 -w)

set(CC_ROM_C "${CMAKE_CURRENT_BINARY_DIR}/cc_rom_headers.c")
file(GLOB_RECURSE CC_ROM_HEADERS CONFIGURE_DEPENDS "${FD}/src/cc/include/*.h")
add_custom_command(OUTPUT "${CC_ROM_C}"
    COMMAND ${Python3_EXECUTABLE} "${FD}/tools/mkrom.py" "${FD}/src/cc/include" "${CC_ROM_C}"
    DEPENDS ${CC_ROM_HEADERS} "${FD}/tools/mkrom.py" VERBATIM)

add_executable(frank_dev_host
    ${FRANK_DEV_SOURCES} ${FRANK_DEV_LIB_SOURCES} "${CC_ROM_C}"
    "${CMAKE_CURRENT_LIST_DIR}/host.c" "${CMAKE_CURRENT_LIST_DIR}/ff_strings.c"
    "${SDK}/host/ff_host.c" "${SDK}/host/host_dir.c"
    "${SDK}/platform/console.c" "${SDK}/drivers/rtc/rtc.c")
set_source_files_properties(${FRANK_DEV_SOURCES} PROPERTIES COMPILE_DEFINITIONS "main=frank_app_main")
target_include_directories(frank_dev_host PRIVATE ${INCS})
target_compile_definitions(frank_dev_host PRIVATE FRANK_HOST=1 FW_NAME="frank-dev" FW_VERSION="${FW_VERSION}"
    FRANK_SDK_VERSION="host")
target_compile_options(frank_dev_host PRIVATE -Wall -Wno-unused-parameter -Wno-unused-function)
add_library(frankdev_lua_host STATIC ${FRANK_DEV_LUA_SOURCES})
target_include_directories(frankdev_lua_host PRIVATE ${INCS})
target_compile_definitions(frankdev_lua_host PRIVATE FRANK_HOST=1)
target_compile_options(frankdev_lua_host PRIVATE -O2 "$<$<COMPILE_LANGUAGE:C>:${FRANK_DEV_LUA_FLAGS}>")
target_link_libraries(frank_dev_host PRIVATE frankdev_tcc_host frankdev_lua_host SDL2::SDL2 pthread m)

# the host unit tests (tests/tests.c): ctest, or build-host/frank_dev_tests
enable_testing()
add_executable(frank_dev_tests "${FD}/tests/tests.c"
    "${FD}/src/ide/doc.c" "${FD}/src/ide/hl.c" "${FD}/src/util/text.c" "${FD}/src/sys/settings.c" "${FD}/src/fs/fsx.c"
    "${SDK}/host/ff_host.c" "${SDK}/host/host_dir.c" "${CMAKE_CURRENT_LIST_DIR}/ff_strings.c")
target_include_directories(frank_dev_tests PRIVATE ${INCS})
target_compile_definitions(frank_dev_tests PRIVATE FRANK_HOST=1)
target_compile_options(frank_dev_tests PRIVATE -Wall -Wno-unused-parameter)
add_test(NAME units COMMAND frank_dev_tests)
