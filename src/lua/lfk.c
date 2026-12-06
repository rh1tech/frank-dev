/*
 * frank-dev — <fk.h> for Lua: the table `fk`, bound to the same functions C
 * programs call (taken from the export table by name, so a function is
 * written once and both languages see it).
 *
 *   fk.text.puts(2, 1, "hello", fk.attr(fk.YELLOW, fk.BLUE))
 *   if fk.gfx.open(320, 240, 8) then fk.gfx.line(0, 0, 319, 239, 14) end
 *   local code, ch = fk.key()            -- nil when no key is waiting
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdlib.h>
#include <string.h>

#include "frank/psram.h"
#include "api/prog.h"
#include "lauxlib.h"
#include "lua.h"
#include "util/text.h"

/* the C API's types (src/cc/include/fk.h) */
typedef struct { unsigned code; unsigned char mods, hid, pad[2]; } key_t_;
typedef struct { unsigned char hid, down, mods, pad; } keyev_t_;
typedef struct { void *fb; int w, h, bpp, pitch, psram, doubled; } gfx_info_t_;
typedef struct { int year, mon, day, hour, min, sec; } time_t_;

static void *fn(const char *name) {
    void *p = exports_lookup(name);
    return p;
}
#define CALL(type, name) ((type)fn(name))

static int opt_int(lua_State *L, int i, int d) { return (int)luaL_optinteger(L, i, d); }
static int int_at(lua_State *L, int i) { return (int)luaL_checkinteger(L, i); }

/* a character: a one-character string, or a code point */
static unsigned char_at(lua_State *L, int i) {
    if (lua_type(L, i) == LUA_TSTRING) {
        const char *s = lua_tostring(L, i);
        return utf8_next(&s);
    }
    return (unsigned)luaL_checkinteger(L, i);
}

/* ---- system ---- */
static int l_yield(lua_State *L) { CALL(void (*)(void), "fk_yield")(); (void)L; return 0; }
static int l_break(lua_State *L) { lua_pushboolean(L, CALL(int (*)(void), "fk_break_requested")()); return 1; }
static int l_time_us(lua_State *L) { lua_pushinteger(L, (lua_Integer)CALL(unsigned long long (*)(void), "fk_time_us")()); return 1; }
static int l_sleep(lua_State *L) { CALL(void (*)(unsigned), "fk_sleep_ms")((unsigned)int_at(L, 1)); return 0; }
static int l_attr(lua_State *L) { lua_pushinteger(L, (opt_int(L, 2, 0) & 15) << 4 | (int_at(L, 1) & 15)); return 1; }

/* ---- keys ---- */
static int push_key(lua_State *L, const key_t_ *k) {
    lua_pushinteger(L, k->code);
    if (k->code < 0x110000 && k->code >= 32) {
        char u[4];
        lua_pushlstring(L, u, (size_t)utf8_put(k->code, u));
    } else {
        lua_pushnil(L);
    }
    lua_pushinteger(L, k->mods);
    lua_pushinteger(L, k->hid);
    return 4;
}
/* code, character (nil for keys that are not one), mods, HID usage; nil when none waits */
static int l_key(lua_State *L) {
    key_t_ k;
    if (!CALL(int (*)(key_t_ *), "fk_key_get")(&k)) return lua_pushnil(L), 1;
    return push_key(L, &k);
}
static int l_key_wait(lua_State *L) {
    key_t_ k;
    CALL(void (*)(key_t_ *), "fk_key_wait")(&k);
    return push_key(L, &k);
}
/* hid, down (boolean), mods; nil when none waits */
static int l_key_event(lua_State *L) {
    keyev_t_ e;
    if (!CALL(int (*)(keyev_t_ *), "fk_key_event")(&e)) return lua_pushnil(L), 1;
    lua_pushinteger(L, e.hid);
    lua_pushboolean(L, e.down);
    lua_pushinteger(L, e.mods);
    return 3;
}

/* ---- text ---- */
static int l_cols(lua_State *L) { lua_pushinteger(L, CALL(int (*)(void), "fk_text_cols")()); return 1; }
static int l_rows(lua_State *L) { lua_pushinteger(L, CALL(int (*)(void), "fk_text_rows")()); return 1; }
static int l_put(lua_State *L) {
    CALL(void (*)(int, int, unsigned, int), "fk_text_put")(int_at(L, 1), int_at(L, 2), char_at(L, 3), opt_int(L, 4, 0x07));
    return 0;
}
static int l_puts(lua_State *L) {
    lua_pushinteger(L, CALL(int (*)(int, int, const char *, int), "fk_text_puts")(int_at(L, 1), int_at(L, 2),
                                                                                 luaL_checkstring(L, 3), opt_int(L, 4, 0x07)));
    return 1;
}
static int l_fill(lua_State *L) {
    CALL(void (*)(int, int, int, int, unsigned, int), "fk_text_fill")(int_at(L, 1), int_at(L, 2), int_at(L, 3), int_at(L, 4),
                                                                     lua_isnoneornil(L, 5) ? ' ' : char_at(L, 5), opt_int(L, 6, 0x07));
    return 0;
}
static int l_tattr(lua_State *L) { CALL(void (*)(int), "fk_text_attr")(int_at(L, 1)); return 0; }
static int l_at(lua_State *L) { CALL(void (*)(int, int), "fk_text_goto")(int_at(L, 1), int_at(L, 2)); return 0; }
static int l_clear(lua_State *L) { CALL(void (*)(int), "fk_text_clear")(opt_int(L, 1, 0x07)); return 0; }
static int l_cursor(lua_State *L) { CALL(void (*)(int), "fk_text_cursor")(lua_toboolean(L, 1)); return 0; }
static int l_color(lua_State *L) { CALL(void (*)(int, unsigned), "fk_color")(int_at(L, 1), (unsigned)luaL_checkinteger(L, 2)); return 0; }

/* ---- graphics ---- */
static int l_gopen(lua_State *L) {
    lua_pushboolean(L, CALL(void *(*)(int, int, int), "fk_gfx_open")(int_at(L, 1), int_at(L, 2), opt_int(L, 3, 8)) != NULL);
    return 1;
}
static int l_gclose(lua_State *L) { CALL(void (*)(void), "fk_gfx_close")(); (void)L; return 0; }
static int l_ginfo(lua_State *L) {
    gfx_info_t_ g;
    if (!CALL(int (*)(gfx_info_t_ *), "fk_gfx_info")(&g)) return lua_pushnil(L), 1;
    lua_createtable(L, 0, 6);
    lua_pushinteger(L, g.w), lua_setfield(L, -2, "w");
    lua_pushinteger(L, g.h), lua_setfield(L, -2, "h");
    lua_pushinteger(L, g.bpp), lua_setfield(L, -2, "bpp");
    lua_pushinteger(L, g.pitch), lua_setfield(L, -2, "pitch");
    lua_pushboolean(L, g.psram), lua_setfield(L, -2, "psram");
    lua_pushboolean(L, g.doubled), lua_setfield(L, -2, "doubled");
    return 1;
}
static int l_gdouble(lua_State *L) { lua_pushboolean(L, CALL(void *(*)(void), "fk_gfx_double")() != NULL); return 1; }
static int l_gflip(lua_State *L) { CALL(void *(*)(void), "fk_gfx_flip")(); (void)L; return 0; }
static int l_gpal(lua_State *L) { CALL(void (*)(int, unsigned), "fk_gfx_palette")(int_at(L, 1), (unsigned)luaL_checkinteger(L, 2)); return 0; }
static int l_gpalget(lua_State *L) { lua_pushinteger(L, CALL(unsigned (*)(int), "fk_gfx_palette_get")(int_at(L, 1))); return 1; }
static int l_gvsync(lua_State *L) { CALL(void (*)(void), "fk_gfx_vsync")(); (void)L; return 0; }
static int l_gframe(lua_State *L) { lua_pushinteger(L, CALL(unsigned (*)(void), "fk_frame_count")()); return 1; }
static int l_gclear(lua_State *L) { CALL(void (*)(int), "fk_gfx_clear")(opt_int(L, 1, 0)); return 0; }
static int l_gpixel(lua_State *L) { CALL(void (*)(int, int, int), "fk_gfx_pixel")(int_at(L, 1), int_at(L, 2), int_at(L, 3)); return 0; }
static int l_gget(lua_State *L) { lua_pushinteger(L, CALL(int (*)(int, int), "fk_gfx_get")(int_at(L, 1), int_at(L, 2))); return 1; }
static int l_gline(lua_State *L) {
    CALL(void (*)(int, int, int, int, int), "fk_gfx_line")(int_at(L, 1), int_at(L, 2), int_at(L, 3), int_at(L, 4), int_at(L, 5));
    return 0;
}
static int l_grect(lua_State *L) {
    CALL(void (*)(int, int, int, int, int), "fk_gfx_rect")(int_at(L, 1), int_at(L, 2), int_at(L, 3), int_at(L, 4), int_at(L, 5));
    return 0;
}
static int l_gfill(lua_State *L) {
    CALL(void (*)(int, int, int, int, int), "fk_gfx_fill")(int_at(L, 1), int_at(L, 2), int_at(L, 3), int_at(L, 4), int_at(L, 5));
    return 0;
}
static int l_gcircle(lua_State *L) {
    CALL(void (*)(int, int, int, int), "fk_gfx_circle")(int_at(L, 1), int_at(L, 2), int_at(L, 3), int_at(L, 4));
    return 0;
}
static int l_gdisc(lua_State *L) {
    CALL(void (*)(int, int, int, int), "fk_gfx_disc")(int_at(L, 1), int_at(L, 2), int_at(L, 3), int_at(L, 4));
    return 0;
}
static int l_gtext(lua_State *L) {
    lua_pushinteger(L, CALL(int (*)(int, int, const char *, int, int), "fk_gfx_text")(
                           int_at(L, 1), int_at(L, 2), luaL_checkstring(L, 3), int_at(L, 4), opt_int(L, 5, -1)));
    return 1;
}
/* a picture as a string of colour bytes, w x h, rows of pitch bytes (default w) */
static int l_gblit(lua_State *L) {
    size_t n;
    const char *s = luaL_checklstring(L, 5, &n);
    const int w = int_at(L, 3), h = int_at(L, 4), pitch = opt_int(L, 6, w);
    luaL_argcheck(L, w >= 0 && h >= 0 && (size_t)pitch * (size_t)(h ? h - 1 : 0) + (size_t)w <= n, 5, "too short");
    CALL(void (*)(int, int, int, int, const void *, int, int), "fk_gfx_blit")(int_at(L, 1), int_at(L, 2), w, h, s, pitch,
                                                                              opt_int(L, 7, -1));
    return 0;
}
static int l_gpace(lua_State *L) { CALL(void (*)(void), "fk_gfx_pace")(); (void)L; return 0; }

/* ---- sound: frames as a string of 16-bit stereo samples (string.pack("<hh", l, r)) ---- */
static int l_aopen(lua_State *L) { lua_pushboolean(L, CALL(int (*)(unsigned), "fk_audio_open")((unsigned)int_at(L, 1)) == 0); return 1; }
static int l_awrite(lua_State *L) {
    size_t n;
    const char *s = luaL_checklstring(L, 1, &n);
    lua_pushinteger(L, CALL(unsigned (*)(const short *, unsigned), "fk_audio_write")((const short *)s, (unsigned)(n / 4)));
    return 1;
}
static int l_afree(lua_State *L) { lua_pushinteger(L, CALL(unsigned (*)(void), "fk_audio_free")()); return 1; }
static int l_aclose(lua_State *L) { CALL(void (*)(void), "fk_audio_close")(); (void)L; return 0; }
static int l_avol(lua_State *L) { CALL(void (*)(unsigned), "fk_audio_volume")((unsigned)int_at(L, 1)); return 0; }
static int l_beep(lua_State *L) { CALL(void (*)(unsigned, unsigned), "fk_beep")((unsigned)int_at(L, 1), (unsigned)opt_int(L, 2, 100)); return 0; }

/* ---- the clock ---- */
static int l_rtc_get(lua_State *L) {
    time_t_ t;
    if (CALL(int (*)(time_t_ *), "fk_rtc_get")(&t)) return lua_pushnil(L), 1;
    lua_createtable(L, 0, 6);
    lua_pushinteger(L, t.year), lua_setfield(L, -2, "year");
    lua_pushinteger(L, t.mon), lua_setfield(L, -2, "month");
    lua_pushinteger(L, t.day), lua_setfield(L, -2, "day");
    lua_pushinteger(L, t.hour), lua_setfield(L, -2, "hour");
    lua_pushinteger(L, t.min), lua_setfield(L, -2, "min");
    lua_pushinteger(L, t.sec), lua_setfield(L, -2, "sec");
    return 1;
}
static int field(lua_State *L, const char *k) {
    lua_getfield(L, 1, k);
    const int v = (int)luaL_checkinteger(L, -1);
    lua_pop(L, 1);
    return v;
}
static int l_rtc_set(lua_State *L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    const time_t_ t = {field(L, "year"), field(L, "month"), field(L, "day"), field(L, "hour"), field(L, "min"), field(L, "sec")};
    lua_pushboolean(L, CALL(int (*)(const time_t_ *), "fk_rtc_set")(&t) == 0);
    return 1;
}

/* ---- the mouse and pads ---- */
static int l_mouse(lua_State *L) {
    int dx, dy, w, b;
    const int moved = CALL(int (*)(int *, int *, int *, int *), "fk_mouse")(&dx, &dy, &w, &b);
    lua_pushinteger(L, dx), lua_pushinteger(L, dy), lua_pushinteger(L, w), lua_pushinteger(L, b), lua_pushboolean(L, moved);
    return 5;
}
static int l_pad(lua_State *L) { lua_pushinteger(L, CALL(unsigned (*)(int), "fk_pad")(opt_int(L, 1, 0))); return 1; }

/* ---- the expansion header ---- */
static int l_gpio_mode(lua_State *L) { lua_pushboolean(L, CALL(int (*)(int, int), "fk_gpio_mode")(int_at(L, 1), int_at(L, 2)) == 0); return 1; }
static int l_gpio_write(lua_State *L) {
    CALL(void (*)(int, int), "fk_gpio_write")(int_at(L, 1), lua_isboolean(L, 2) ? lua_toboolean(L, 2) : int_at(L, 2));
    return 0;
}
static int l_gpio_read(lua_State *L) { lua_pushinteger(L, CALL(int (*)(int), "fk_gpio_read")(int_at(L, 1))); return 1; }
static int l_pwm_start(lua_State *L) {
    lua_pushboolean(L, CALL(int (*)(int, unsigned, unsigned), "fk_pwm_start")(int_at(L, 1), (unsigned)int_at(L, 2),
                                                                            (unsigned)opt_int(L, 3, 500)) == 0);
    return 1;
}
static int l_pwm_duty(lua_State *L) { CALL(void (*)(int, unsigned), "fk_pwm_duty")(int_at(L, 1), (unsigned)int_at(L, 2)); return 0; }
static int l_pwm_stop(lua_State *L) { CALL(void (*)(int), "fk_pwm_stop")(int_at(L, 1)); return 0; }
static int l_i2c_open(lua_State *L) { lua_pushboolean(L, CALL(int (*)(unsigned), "fk_i2c_open")((unsigned)opt_int(L, 1, 100000)) == 0); return 1; }
static int l_i2c_write(lua_State *L) {
    size_t n;
    const char *s = luaL_checklstring(L, 2, &n);
    lua_pushinteger(L, CALL(int (*)(int, const void *, unsigned, int), "fk_i2c_write")(int_at(L, 1), s, (unsigned)n, lua_toboolean(L, 3)));
    return 1;
}
static int l_i2c_read(lua_State *L) {
    const int n = int_at(L, 2);
    luaL_argcheck(L, n >= 0 && n <= 4096, 2, "0..4096");
    luaL_Buffer b;
    char *p = luaL_buffinitsize(L, &b, (size_t)n);
    const int r = CALL(int (*)(int, void *, unsigned, int), "fk_i2c_read")(int_at(L, 1), p, (unsigned)n, lua_toboolean(L, 3));
    if (r < 0) return lua_pushnil(L), 1;
    luaL_pushresultsize(&b, (size_t)r);
    return 1;
}
static int l_i2c_close(lua_State *L) { CALL(void (*)(void), "fk_i2c_close")(); (void)L; return 0; }
static int l_spi_open(lua_State *L) {
    lua_pushboolean(L, CALL(int (*)(unsigned, int), "fk_spi_open")((unsigned)opt_int(L, 1, 1000000), opt_int(L, 2, 0)) == 0);
    return 1;
}
static int l_spi_transfer(lua_State *L) {
    size_t n;
    const char *s = luaL_checklstring(L, 1, &n);
    luaL_Buffer b;
    char *p = luaL_buffinitsize(L, &b, n);
    if (CALL(int (*)(const void *, void *, unsigned), "fk_spi_transfer")(s, p, (unsigned)n) < 0) return lua_pushnil(L), 1;
    luaL_pushresultsize(&b, n);
    return 1;
}
static int l_spi_close(lua_State *L) { CALL(void (*)(void), "fk_spi_close")(); (void)L; return 0; }

/* ---- the network ---- */
typedef struct { int ready, online; char ssid[33], ip[16]; int rssi; } net_t_;
static const char *net_err(void) { return CALL(const char *(*)(void), "fk_net_error")(); }
static int fail(lua_State *L) {
    lua_pushnil(L);
    lua_pushstring(L, net_err());
    return 2;
}
static int l_net_status(lua_State *L) {
    net_t_ n;
    CALL(int (*)(net_t_ *), "fk_net_status")(&n);
    lua_createtable(L, 0, 5);
    lua_pushboolean(L, n.ready), lua_setfield(L, -2, "ready");
    lua_pushboolean(L, n.online), lua_setfield(L, -2, "online");
    lua_pushstring(L, n.ssid), lua_setfield(L, -2, "ssid");
    lua_pushstring(L, n.ip), lua_setfield(L, -2, "ip");
    lua_pushinteger(L, n.rssi), lua_setfield(L, -2, "rssi");
    return 1;
}
/* a list of {ssid, rssi, encryption, channel} */
static int l_net_scan(lua_State *L) {
    static char out[2048] FRANK_PSRAM_BSS;
    if (CALL(int (*)(char *, int), "fk_wifi_scan")(out, sizeof out)) return fail(L);
    lua_newtable(L);
    int k = 0;
    for (char *l = out; *l;) {
        char *e = strchr(l, '\n');
        if (e) *e = 0;
        char *f[4] = {l, "", "", ""};
        for (int i = 1; i < 4; i++) {
            char *c = strrchr(l, ',');
            if (!c) break;
            *c = 0;
            f[4 - i] = c + 1;
        }
        lua_createtable(L, 0, 4);
        lua_pushstring(L, f[0]), lua_setfield(L, -2, "ssid");
        lua_pushinteger(L, atoi(f[1])), lua_setfield(L, -2, "rssi");
        lua_pushinteger(L, atoi(f[2])), lua_setfield(L, -2, "encryption");
        lua_pushinteger(L, atoi(f[3])), lua_setfield(L, -2, "channel");
        lua_rawseti(L, -2, ++k);
        if (!e) break;
        l = e + 1;
    }
    return 1;
}
static int l_net_join(lua_State *L) {
    if (CALL(int (*)(const char *, const char *), "fk_wifi_join")(luaL_checkstring(L, 1), luaL_optstring(L, 2, ""))) return fail(L);
    lua_pushboolean(L, 1);
    return 1;
}
static int l_net_quit(lua_State *L) { CALL(int (*)(void), "fk_wifi_quit")(); (void)L; return 0; }
static int l_net_dns(lua_State *L) {
    char ip[16];
    if (CALL(int (*)(const char *, char *), "fk_dns")(luaL_checkstring(L, 1), ip)) return fail(L);
    lua_pushstring(L, ip);
    return 1;
}
/* fk.net.open("tcp" | "tls" | "udp", host, port): a socket, or nil and the error */
static int l_net_open(lua_State *L) {
    static const char *const types[] = {"tcp", "tls", "udp", NULL};
    const int t = luaL_checkoption(L, 1, "tcp", types);
    const int id = CALL(int (*)(int, const char *, int), "fk_sock_open")(t, luaL_checkstring(L, 2), int_at(L, 3));
    if (id < 0) return fail(L);
    lua_pushinteger(L, id);
    return 1;
}
static int l_net_send(lua_State *L) {
    size_t n;
    const char *s = luaL_checklstring(L, 2, &n);
    const int r = CALL(int (*)(int, const void *, int), "fk_sock_send")(int_at(L, 1), s, (int)n);
    if (r < 0) return fail(L);
    lua_pushinteger(L, r);
    return 1;
}
/* what has come (maybe ""), or nil when it is closed and empty */
static int l_net_recv(lua_State *L) {
    const int max = opt_int(L, 2, 4096);
    luaL_argcheck(L, max > 0 && max <= 65536, 2, "1..65536");
    luaL_Buffer b;
    char *p = luaL_buffinitsize(L, &b, (size_t)max);
    const int r = CALL(int (*)(int, void *, int), "fk_sock_recv")(int_at(L, 1), p, max);
    if (r < 0) return lua_pushnil(L), 1;
    luaL_pushresultsize(&b, (size_t)r);
    return 1;
}
static int l_net_close(lua_State *L) { CALL(int (*)(int), "fk_sock_close")(int_at(L, 1)); return 0; }
/* the body and the status, or nil and the error */
static int l_net_get(lua_State *L) {
    const int cap = opt_int(L, 2, 65536);
    luaL_argcheck(L, cap >= 256 && cap <= 1024 * 1024, 2, "256..1048576");
    luaL_Buffer b;
    char *p = luaL_buffinitsize(L, &b, (size_t)cap);
    int status = 0;
    const int n = CALL(int (*)(const char *, void *, int, int *), "fk_http_get")(luaL_checkstring(L, 1), p, cap, &status);
    if (n < 0) return fail(L);
    luaL_pushresultsize(&b, (size_t)n);
    lua_pushinteger(L, status);
    return 2;
}

/* ---- the tape ---- */
static int l_tape_open(lua_State *L) { lua_pushboolean(L, CALL(int (*)(void), "fk_tape_open")() == 0); return 1; }
static int l_tape_close(lua_State *L) { CALL(void (*)(void), "fk_tape_close")(); (void)L; return 0; }
static int l_tape_level(lua_State *L) { lua_pushinteger(L, CALL(int (*)(void), "fk_tape_level")()); return 1; }
/* a list of pulses {us, level} as two arrays: durations and levels */
static int l_tape_read(lua_State *L) {
    static unsigned p[1024] FRANK_PSRAM_BSS;
    const int n = CALL(int (*)(unsigned *, int), "fk_tape_read")(p, opt_int(L, 1, 1024) > 1024 ? 1024 : opt_int(L, 1, 1024));
    lua_createtable(L, n, 0);
    lua_createtable(L, n, 0);
    for (int i = 0; i < n; i++) {
        lua_pushinteger(L, p[i] & 0x7FFFFFFFu), lua_rawseti(L, -3, i + 1);
        lua_pushinteger(L, p[i] >> 31), lua_rawseti(L, -2, i + 1);
    }
    return 2;
}

/* ---- the table ---- */
static const luaL_Reg top[] = {
    {"yield", l_yield}, {"break_requested", l_break}, {"time_us", l_time_us}, {"sleep", l_sleep},
    {"attr", l_attr}, {"key", l_key}, {"key_wait", l_key_wait}, {"key_event", l_key_event},
    {"mouse", l_mouse}, {"pad", l_pad}, {"beep", l_beep}, {NULL, NULL}};
static const luaL_Reg text[] = {
    {"cols", l_cols}, {"rows", l_rows}, {"put", l_put}, {"puts", l_puts}, {"fill", l_fill}, {"attr", l_tattr},
    {"at", l_at}, {"clear", l_clear}, {"cursor", l_cursor}, {"color", l_color}, {NULL, NULL}};
static const luaL_Reg gfx[] = {
    {"open", l_gopen}, {"close", l_gclose}, {"info", l_ginfo}, {"double", l_gdouble}, {"flip", l_gflip},
    {"palette", l_gpal}, {"palette_get", l_gpalget}, {"vsync", l_gvsync}, {"frame", l_gframe}, {"clear", l_gclear},
    {"pixel", l_gpixel}, {"get", l_gget}, {"line", l_gline}, {"rect", l_grect}, {"fill", l_gfill},
    {"circle", l_gcircle}, {"disc", l_gdisc}, {"text", l_gtext}, {"blit", l_gblit}, {"pace", l_gpace}, {NULL, NULL}};
static const luaL_Reg audio[] = {
    {"open", l_aopen}, {"write", l_awrite}, {"free", l_afree}, {"close", l_aclose}, {"volume", l_avol},
    {"beep", l_beep}, {NULL, NULL}};
static const luaL_Reg rtc[] = {{"get", l_rtc_get}, {"set", l_rtc_set}, {NULL, NULL}};
static const luaL_Reg gpio[] = {{"mode", l_gpio_mode}, {"write", l_gpio_write}, {"read", l_gpio_read}, {NULL, NULL}};
static const luaL_Reg pwm[] = {{"start", l_pwm_start}, {"duty", l_pwm_duty}, {"stop", l_pwm_stop}, {NULL, NULL}};
static const luaL_Reg i2c[] = {{"open", l_i2c_open}, {"write", l_i2c_write}, {"read", l_i2c_read}, {"close", l_i2c_close}, {NULL, NULL}};
static const luaL_Reg tape[] = {{"open", l_tape_open}, {"close", l_tape_close}, {"read", l_tape_read}, {"level", l_tape_level}, {NULL, NULL}};
static const luaL_Reg net[] = {
    {"status", l_net_status}, {"scan", l_net_scan}, {"join", l_net_join}, {"quit", l_net_quit}, {"dns", l_net_dns},
    {"open", l_net_open}, {"send", l_net_send}, {"recv", l_net_recv}, {"close", l_net_close}, {"get", l_net_get},
    {NULL, NULL}};
static const luaL_Reg spi[] = {{"open", l_spi_open}, {"transfer", l_spi_transfer}, {"close", l_spi_close}, {NULL, NULL}};

static const struct { const char *name; lua_Integer v; } consts[] = {
    {"BLACK", 0}, {"BLUE", 1}, {"GREEN", 2}, {"CYAN", 3}, {"RED", 4}, {"MAGENTA", 5}, {"BROWN", 6}, {"GREY", 7},
    {"DARKGREY", 8}, {"LIGHTBLUE", 9}, {"LIGHTGREEN", 10}, {"LIGHTCYAN", 11}, {"LIGHTRED", 12}, {"PINK", 13},
    {"YELLOW", 14}, {"WHITE", 15},
    {"KEY_BS", 8}, {"KEY_TAB", 9}, {"KEY_ENTER", 13}, {"KEY_ESC", 27}, {"KEY_UP", 0x110000}, {"KEY_DOWN", 0x110001},
    {"KEY_LEFT", 0x110002}, {"KEY_RIGHT", 0x110003}, {"KEY_HOME", 0x110004}, {"KEY_END", 0x110005},
    {"KEY_PGUP", 0x110006}, {"KEY_PGDN", 0x110007}, {"KEY_INS", 0x110008}, {"KEY_DEL", 0x110009},
    {"KEY_F1", 0x11000A}, {"KEY_F2", 0x11000B}, {"KEY_F3", 0x11000C}, {"KEY_F4", 0x11000D}, {"KEY_F5", 0x11000E},
    {"KEY_F6", 0x11000F}, {"KEY_F7", 0x110010}, {"KEY_F8", 0x110011}, {"KEY_F9", 0x110012}, {"KEY_F10", 0x110013},
    {"KEY_F11", 0x110014}, {"KEY_F12", 0x110015}, {"KEY_BREAK", 0x110016},
    {"MOD_SHIFT", 1}, {"MOD_CTRL", 2}, {"MOD_ALT", 4},
    {"PAD_UP", 0x1}, {"PAD_DOWN", 0x2}, {"PAD_LEFT", 0x4}, {"PAD_RIGHT", 0x8}, {"PAD_A", 0x10}, {"PAD_B", 0x20},
    {"PAD_X", 0x40}, {"PAD_Y", 0x80}, {"PAD_L1", 0x100}, {"PAD_R1", 0x200}, {"PAD_START", 0x1000}, {"PAD_SELECT", 0x2000},
    {"MOUSE_LEFT", 1}, {"MOUSE_RIGHT", 2}, {"MOUSE_MIDDLE", 4},
    {"GPIO_IN", 0}, {"GPIO_OUT", 1}, {"GPIO_PULLUP", 2}, {"GPIO_PULLDOWN", 3},
};

static void sub(lua_State *L, const char *name, const luaL_Reg *r) {
    lua_newtable(L);
    luaL_setfuncs(L, r, 0);
    lua_setfield(L, -2, name);
}

int luaopen_fk(lua_State *L) {
    luaL_newlib(L, top);
    sub(L, "text", text);
    sub(L, "gfx", gfx);
    sub(L, "audio", audio);
    sub(L, "rtc", rtc);
    sub(L, "gpio", gpio);
    sub(L, "pwm", pwm);
    sub(L, "i2c", i2c);
    sub(L, "spi", spi);
    sub(L, "net", net);
    sub(L, "tape", tape);
    for (unsigned i = 0; i < sizeof consts / sizeof consts[0]; i++) {
        lua_pushinteger(L, consts[i].v);
        lua_setfield(L, -2, consts[i].name);
    }
    return 1;
}
