# frank-dev's sources: the firmware (CMakeLists.txt) and the desktop build (host/)
# SPDX-License-Identifier: GPL-3.0-or-later
set(FRANK_DEV_SOURCES
    src/main.c
    src/video/vid.c
    src/kbd/kbd.c
    src/term/term.c
    src/util/text.c
    src/sys/sys.c
    src/sys/clock.c
    src/sys/settings.c
    src/ui/ui.c
    src/fs/fsx.c
    src/cmdr/cmdr.c
    src/cmdr/view.c
    src/cmdr/sh.c
    src/api/prog.c
    src/api/exports.c
    src/api/guard.c
    src/api/audio.c
    src/api/gfx.c
    src/api/dev.c
    src/api/tape.c
    src/api/thread.c
    src/api/lib.c
    src/app/app.c
    src/media/image.c
    src/media/music.c
    src/ui/filedlg.c
    src/ui/canvas.c
    src/ui/setup.c
    src/sys/welcome.c
    src/sys/crash.c
    src/sys/bench.c
    src/player/uf2.c
    src/player/inflate.c
    src/ide/doc.c
    src/ide/hl.c
    src/ide/ide.c
    src/ide/target.c
    src/cc/tcc_frank.c
    src/cc/fkas.c
    src/cc/gcc295.c
    src/cc/gcc295_rt.c
    src/net/net.c
    src/net/net_api.c
    src/lua/lua_run.c
    src/lua/lfk.c
    src/lang/lang.c
)

# the decoders and libraries (third_party/media, cjson, regex: public domain, MIT), small rather than fast
set(FRANK_DEV_LIB_SOURCES
    third_party/media/picojpeg.c
    third_party/media/hxcmod.c
    third_party/cjson/cJSON.c
    third_party/regex/re.c
)

# Lua 5.4 (third_party/lua, unmodified; MIT): its C library calls become the
# run's through src/lua/lua_frank.h, included before every file
file(GLOB FRANK_DEV_LUA_SOURCES ${CMAKE_CURRENT_LIST_DIR}/third_party/lua/*.c)
set(FRANK_DEV_LUA_FLAGS -w -include ${CMAKE_CURRENT_LIST_DIR}/src/lua/lua_frank.h)
