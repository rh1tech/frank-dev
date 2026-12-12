# The API: `<fk.h>`

`<fk.h>` (`src/cc/include/fk.h`) is the firmware's API for programs. The same
functions serve C compiled on the board (TinyCC, gcc), C built on a PC
(`tools/fkcc`) and Lua (the table `fk`). A program binds to them by name when
it runs, so it keeps working across firmware updates.

Conventions:

- Strings are UTF-8, and a character is a Unicode code point.
- A text attribute is the PC's: `background << 4 | foreground`, 16 colours
  (`FK_ATTR(fg, bg)`, the `FK_BLACK` .. `FK_WHITE` names below).
- Everything a program takes is given back when it ends: the screen goes back
  to text, sound stops, pins, sockets, files and memory are released.
- Calls into the firmware keep the board alive. A long loop that calls none
  should call `fk_yield()` now and then, so that the board stays responsive
  (Ctrl+C stops such a loop anyway: a timer interrupt sees it).

In Lua, `fk.attr(fg, bg)` makes an attribute, sub-tables group the functions
(`fk.text`, `fk.gfx`, `fk.audio`, `fk.rtc`, `fk.gpio`, `fk.pwm`, `fk.i2c`,
`fk.spi`, `fk.tape`, `fk.net`), the constants drop the `FK_` prefix
(`fk.YELLOW`, `fk.KEY_UP`, `fk.PAD_A`), and calls that fail return `nil` (with
an error message where there is one) or `false`.

## System

```c
void fk_yield(void);                 /* service the board: keys, the console, the watchdog */
int fk_break_requested(void);        /* 1 after Ctrl+Break, for a program that wants to stop itself */
unsigned long long fk_time_us(void); /* microseconds since boot */
void fk_sleep_ms(unsigned ms);
void fk_error_at(const char *file, int line, const char *msg);   /* a script failed there (interpreters) */
void *fk_sym(const char *name);      /* a firmware function by its name, NULL: none */
```

`fk_error_at` is for interpreters ([languages.md](languages.md)): the IDE
shows the message after the run and jumps to the line. `fk_sym` finds any
function of this API or the C library by name, as BBC BASIC's `SYS` does.

Lua: `fk.yield()`, `fk.break_requested()` (a boolean), `fk.time_us()`,
`fk.sleep(ms)`.

## Keys

```c
typedef struct {
    unsigned code;          /* a character, or FK_KEY_* */
    unsigned char mods;     /* FK_MOD_SHIFT | FK_MOD_CTRL | FK_MOD_ALT */
    unsigned char hid;      /* the HID usage of the key */
    unsigned char pad[2];
} fk_key_t;
int fk_key_get(fk_key_t *k);   /* 1 and *k, or 0 when no key is waiting */
void fk_key_wait(fk_key_t *k); /* waits for one */
```

`code` is the character typed (with the RU/EN layout and Shift applied) or one
of `FK_KEY_BS` (8), `FK_KEY_TAB` (9), `FK_KEY_ENTER` (13), `FK_KEY_ESC` (27),
`FK_KEY_UP`, `_DOWN`, `_LEFT`, `_RIGHT`, `_HOME`, `_END`, `_PGUP`, `_PGDN`,
`_INS`, `_DEL`, `FK_KEY_F1` .. `FK_KEY_F12`, `FK_KEY_BREAK` (the special keys
are above 0x10FFFF, so they never collide with a character). Keys repeat
while held.

For games, every key going down and up:

```c
typedef struct {
    unsigned char hid;      /* 0x04 'a' .. 0x1D 'z', 0x1E '1' .. 0x27 '0', 0x28 Enter, 0x2C space,
                               0x4F-0x52 right left down up, 0xE0-0xE7 Ctrl Shift Alt GUI (left, right) */
    unsigned char down;     /* 1 pressed, 0 released */
    unsigned char mods;     /* FK_MOD_* after this event */
    unsigned char pad;
} fk_keyev_t;
int fk_key_event(fk_keyev_t *e);   /* 1 and *e, or 0 when none is waiting */
```

Both queues fill from the same keyboard (PS/2 or USB); a game that reads
events should also drain `fk_key_get()` so typed keys do not pile up.

Lua: `fk.key()` returns `code, char, mods, hid` (`char` is the character as a
string, `nil` for a special key), or `nil` when no key waits;
`fk.key_wait()` the same, waiting; `fk.key_event()` returns
`hid, down, mods` (`down` a boolean) or `nil`.

## The text screen

The text screen is 80x30 cells at 640x480 or 100x37 at 800x600 (the
settings'); `printf`, `puts` and the rest write to it, scrolling, from where
`fk_text_goto` put the cursor.

```c
int fk_text_cols(void);
int fk_text_rows(void);
void fk_text_put(int x, int y, unsigned cp, int attr);          /* one character */
int fk_text_puts(int x, int y, const char *s, int attr);        /* the cells written */
void fk_text_fill(int x, int y, int w, int h, unsigned cp, int attr);
void fk_text_attr(int attr);      /* the attribute printf and the like use */
void fk_text_goto(int x, int y);  /* where printf writes next */
void fk_text_where(int *x, int *y); /* where that is now (in the window) */
void fk_text_window(int x, int y, int w, int h);   /* printf's window; w 0: the screen */
void fk_text_at(int x, int y);     /* the cursor in the window */
void fk_text_clear(int attr);
void fk_text_cursor(int on);
void fk_color(int index, unsigned rgb);   /* one of the 16 colours, 0xRRGGBB */
```

Lua (`fk.text`): `cols()`, `rows()`, `put(x, y, ch, attr)` (`ch` a
one-character string or a code point), `puts(x, y, s, attr)`,
`fill(x, y, w, h, ch, attr)`, `attr(a)`, `at(x, y)`, `clear(attr)`,
`cursor(on)`, `color(i, rgb)`. The attribute defaults to 0x07.

## Graphics

| Mode | Colours | Buffer |
|---|---|---|
| 320x240, 4 bits | 16, a palette | SRAM |
| 320x240, 8 bits | 256, a palette | SRAM |
| 320x240, 16 bits | BGR555 (5 bits each of red, green, blue from bit 0), no palette | PSRAM |
| 640x480, 1, 2, 4, 8 bits | 2, 4, 16, 256 | SRAM for 1 bit, PSRAM above |
| 800x600, 1, 2, 4 bits | 2, 4, 16 | PSRAM |

320x240 pixels are 2x2 on the 640x480 screen. A build for PIO HDMI
(`build.sh -pio`) has the 320x240 modes at 4 and 8 bits and the 640x480 ones
at 1, 2 and 4; a VGA build (`build.sh -vga`) the 320x240 ones at 4, 8 and 16
bits and the 640x480 ones at 1, 2, 4 and 8, in 64 colours (two bits a channel):
`fk_gfx_open` returns NULL for the others. The buffer is rows of `pitch`
bytes; in a byte the leftmost pixel is in the high bits. A colour is a palette
index (a BGR555 value at 16 bits).

```c
typedef struct {
    void *fb;               /* the buffer drawn on */
    int w, h, bpp, pitch;
    int psram, doubled;     /* the buffer is in PSRAM; there are two */
} fk_gfx_info_t;
void *fk_gfx_open(int w, int h, int bpp);  /* the buffer, or NULL: no such mode, or no memory */
void fk_gfx_close(void);                   /* back to text */
int fk_gfx_info(fk_gfx_info_t *i);         /* 1 in graphics, 0 in text */
void *fk_gfx_double(void);                 /* a second buffer to draw on; NULL: no memory */
void *fk_gfx_flip(void);                   /* show the one drawn at the next frame; the one to draw on now */
void *fk_gfx_buffer(void);                 /* the buffer to draw on */
void fk_gfx_palette(int index, unsigned rgb);   /* 0xRRGGBB, shown at once */
unsigned fk_gfx_palette_get(int index);
void fk_gfx_vsync(void);                   /* until the next frame begins */
unsigned fk_frame_count(void);             /* frames shown since boot (60 a second at 640x480) */
void fk_gfx_pace(void);                    /* see below */
unsigned char *fk_gfx_mode(int w, int h);  /* the old call: 320x240x8, (0, 0) back to text */
```

Drawing, clipped to the screen:

```c
void fk_gfx_clear(int c);
void fk_gfx_pixel(int x, int y, int c);
int fk_gfx_get(int x, int y);              /* -1 off the screen */
void fk_gfx_line(int x0, int y0, int x1, int y1, int c);
void fk_gfx_rect(int x, int y, int w, int h, int c);
void fk_gfx_fill(int x, int y, int w, int h, int c);
void fk_gfx_circle(int cx, int cy, int r, int c);
void fk_gfx_disc(int cx, int cy, int r, int c);
/* a picture of one byte a pixel (two at 16 bits), rows of pitch bytes;
 * pixels of colour key are left out (-1: none) */
void fk_gfx_blit(int x, int y, int w, int h, const void *src, int pitch, int key);
/* text in the screen's 8x16 font, fg on bg (-1: transparent); the width drawn */
int fk_gfx_text(int x, int y, const char *s, int fg, int bg);
```

A PSRAM buffer is copied to the screen by core 1, a few rows ahead of the
beam. If a program redraws all of a big screen every frame it can outrun that
copying and leave rows black for a frame: the `fk_gfx_*` drawing calls pace
themselves; a program writing the buffer itself calls `fk_gfx_pace()` every
row or so (it waits at most 0.4 ms). With two buffers, `fk_gfx_flip()` swaps
them at the vertical blank and returns the one to draw on next.

Lua (`fk.gfx`): `open(w, h, bpp)` (a boolean; `bpp` defaults to 8),
`close()`, `info()` (a table `{w, h, bpp, pitch, psram, doubled}` or `nil`),
`double()`, `flip()`, `palette(i, rgb)`, `palette_get(i)`, `vsync()`,
`frame()`, `clear(c)`, `pixel(x, y, c)`, `get(x, y)`, `line(...)`,
`rect(...)`, `fill(...)`, `circle(...)`, `disc(...)`,
`text(x, y, s, fg, bg)`, `blit(x, y, w, h, s, pitch, key)` (the picture as a
string of colour bytes), `pace()`.

### Raster effects

PicoMite V8's `FRAMEBUFFER WARPH`, `WARPV`, `AFFINE` and `SPAN`, written
afresh: a source picture in the screen's own format (rows of `pitch` bytes)
drawn onto the buffer being drawn on, each row, column or pixel from where its
own numbers say. A source pixel equal to `key` is left out (-1: none); `wrap`
brings what falls off the source's edge back from the other side. 8 and 16
bits are the fast ones.

```c
/* every screen row y from source row sy[y] (NULL: y; -1: left as it is; the
 * source may be taller than the screen), moved across by dx[y], wrapping:
 * a road with curves and hills, parallax */
void fk_gfx_warp_h(const void *src, int pitch, const short *dx, const short *sy, int key);
/* every column x moved down by dy[x], wrapping: water, a flag */
void fk_gfx_warp_v(const void *src, int pitch, const short *dy, int key);
/* screen (x, y) shows source (m[0]x + m[1]y + m[2], m[3]x + m[4]y + m[5]), 16.16 */
void fk_gfx_affine(const void *src, int sw, int sh, int pitch, const int m[6], int key, int wrap);
/* turned deg degrees about its (sx, sy), zoomed per mille, that point at (cx, cy) */
void fk_gfx_rotozoom(const void *src, int sw, int sh, int pitch, int sx, int sy, int deg, int zoom,
                     int cx, int cy, int key, int wrap);
/* n rows from y0, each from 6 ints: x0, x1, u, v, du, dv (16.16): a floor in
 * perspective, a window of any shape */
void fk_gfx_span(const void *src, int sw, int sh, int pitch, int y0, int n, const int *rows, int key, int wrap);
```

`examples/demos/road.c` (a racing road), `mode7.c` (a turning floor) and
`rotozoom.c` (turned, zoomed, rippled) use them. Lua: `fk.gfx.warp_h(src,
pitch, dx [, sy [, key]])`, `warp_v(src, pitch, dy [, key])`,
`rotozoom(src, sw, sh, pitch, sx, sy, deg, zoom, cx, cy [, key [, wrap]])`,
the source a string, the offsets tables.

## Pictures

PNG, JPEG (progressive too), BMP, GIF (its first frame) and TGA, decoded into
PSRAM (stb_image); a JPEG too big for that is decoded at an eighth of its size
as it goes (picojpeg), then made to fit.

```c
/* RGB888 made to fit max_w x max_h (0: as it is), in your heap (free() it) */
unsigned char *fk_image_load(const char *path, int max_w, int max_h, int *w, int *h);
/* onto the graphics screen at (x, y), fitted to max_w x max_h (0: the screen):
 * the 16-bit mode as it is, the others in the palette's nearest colours */
int fk_image_draw(const char *path, int x, int y, int max_w, int max_h);   /* 0 or -1 */
```

Lua (`fk.image`): `draw(path [, x, y, w, h])`, `load(path [, w, h])` (w, h
and the RGB bytes as a string). The commander shows pictures full screen (F3
or Enter; PgUp/PgDn the folder's others).

## Sound

16-bit stereo frames (left first) at any rate, resampled to 44.1 kHz and
played on the output chosen (F9: the I2S DAC, PWM or HDMI). A write waits
for room, so a program that writes its sound as it makes it runs at the
sound's pace; the firmware keeps 93 ms queued and feeds the outputs from a
timer, so a program may spend a while between writes.

```c
int fk_audio_open(unsigned rate);                    /* 0, or -1 */
unsigned fk_audio_write(const short *lr, unsigned frames);
unsigned fk_audio_free(void);      /* frames that fit without waiting */
void fk_audio_close(void);
void fk_audio_volume(unsigned v);  /* 0..100 for this run (the settings' comes back) */
void fk_beep(unsigned hz, unsigned ms);   /* a square wave; returns when it has played */
```

Lua (`fk.audio`): `open(rate)`, `write(s)` (frames as a string of
`string.pack("<hh", l, r)`; the frames written), `free()`, `close()`,
`volume(v)`, `beep(hz, ms)` (also `fk.beep`).

### Music and sound effects

A sound file plays in the background (PicoMite V8's `PLAY MP3`): MP3, FLAC,
WAV or MOD, decoded a little at a time whenever the program calls the
firmware, and mixed with the stream above and the effects below. Up to eight
effects play at once over everything else, each with a volume, a pan, a speed
and a loop that can change while it plays (`PLAY MODSAMPLE` with `LOOP`,
`CHANGE` and `STOP`). A stop fades out over 5 ms rather than clicking. Music
and effects end with the program.

```c
typedef struct { int state; unsigned pos_ms, len_ms; } fk_music_t;  /* state: 0 none, 1 playing, 2 paused, 3 ended */
int fk_music_play(const char *path);    /* 0, or -1 */
void fk_music_stop(void);
void fk_music_pause(int on);
void fk_music_seek(int seconds);        /* from where it is */
void fk_music_volume(unsigned v);       /* 0..100 */
int fk_music_info(fk_music_t *m);

int fk_sound_load(const char *wav);     /* a WAV of any rate: its number, or -1 */
void fk_sound_free(int sound);
int fk_sound_play(int sound, int vol, int pan, unsigned speed, int loop);   /* the voice 0..7, or -1 */
void fk_sound_change(int voice, int vol, int pan, unsigned speed);         /* -1, -1000, 0: kept */
void fk_sound_stop(int voice);          /* -1: all */
int fk_sound_playing(int voice);
```

`vol` 0..100, `pan` -100 (left) .. 100, `speed` per mille of the recorded
one (1000 or 0: as it is). `examples/music.c` plays a song with effects over
it. Lua: `fk.music.play(path)`, `stop()`, `pause([on])`, `seek(s)`,
`volume(v)`, `info()` (the state as a word, then the position and the length
in ms); `fk.sound.load(path)`, `free(n)`, `play(n [, vol, pan, speed, loop])`,
`change(voice [, vol, pan, speed])`, `stop([voice])`, `playing(voice)`.

## Threads

PicoMite V8's `THREAD START`, for C: a function runs alongside `main()` on a
stack of its own. They take turns where the program waits (`fk_yield`,
`fk_sleep_ms`, `fk_gfx_vsync`, `fk_key_wait` give way at once; `fk_key_get`
after 10 ms) and at `fk_thread_yield()`, never inside a library call, so the
firmware is never entered twice and threads need no locks between those
points. They end with the program.

```c
int fk_thread_start(void (*fn)(void *), void *arg, unsigned stack);   /* the thread 1..7, or -1 */
void fk_thread_yield(void);
int fk_thread_alive(int thread);
void fk_thread_join(int thread);
void fk_thread_exit(void);              /* this one ends (main's: the program) */
int fk_thread_self(void);               /* 0: main */
```

`examples/threads.c`: three counters at their own pace. (Lua has coroutines.)

## The clock

The board's DS3231, local time.

```c
typedef struct { int year, mon, day, hour, min, sec; } fk_time_t;   /* 2026, 1..12, 1..31, 0..23... */
int fk_rtc_get(fk_time_t *t);      /* 0, or -1 when the clock has no valid time */
int fk_rtc_set(const fk_time_t *t);
```

`int fk_time_sync(void)` sets it from the internet (SNTP, `pool.ntp.org`) in
the settings' time zone (`[time] zone`, the shell's `tz`): 0, or -1; Lua
`fk.time_sync()`.

`time()` and `clock()` of the C library use it too. Lua (`fk.rtc`): `get()`
returns `{year, month, day, hour, min, sec}` or `nil`; `set(t)` takes the same
table; `os.time()` and `os.date()` work.

## The mouse and pads

```c
int fk_mouse(int *dx, int *dy, int *wheel, int *buttons);  /* 1 if it moved or clicked since the last call */
unsigned fk_pad(int n);   /* pad 0 or 1: the buttons held */
```

Buttons: `FK_MOUSE_LEFT`, `_RIGHT`, `_MIDDLE`; `FK_PAD_UP`, `_DOWN`, `_LEFT`,
`_RIGHT`, `_A` (the bottom face button; B on a NES pad), `_B`, `_X`, `_Y`,
`_L1`, `_R1`, `_START`, `_SELECT`. The mouse is PS/2 (or USB in the release
build); the pads are NES/SNES pads or USB gamepads.

Lua: `fk.mouse()` returns `dx, dy, wheel, buttons, moved`; `fk.pad(n)`.

## The expansion header

GPIO 31 to 35; other pins are refused (-1). I2C is on 34 (SDA) and 35 (SCL);
SPI (in software, up to some 10 MHz) on 32 (MISO), 34 (SCK) and 35 (MOSI),
with a chip select of the program's own (33 is free for it). I2C and SPI share
34 and 35. A pin is the program's until it ends.

```c
int fk_gpio_mode(int pin, int mode);   /* FK_GPIO_IN, _OUT, _PULLUP, _PULLDOWN; 0 or -1 */
void fk_gpio_write(int pin, int v);
int fk_gpio_read(int pin);
int fk_pwm_start(int pin, unsigned hz, unsigned duty);   /* 8 Hz..1 MHz, duty 0..1000 */
void fk_pwm_duty(int pin, unsigned duty);
void fk_pwm_stop(int pin);
int fk_i2c_open(unsigned hz);          /* 100000 or 400000, say */
int fk_i2c_write(int addr, const void *buf, unsigned n, int nostop);   /* bytes, or -1 */
int fk_i2c_read(int addr, void *buf, unsigned n, int nostop);
void fk_i2c_close(void);
int fk_spi_open(unsigned hz, int mode);                  /* mode 0..3 */
int fk_spi_transfer(const void *tx, void *rx, unsigned n);  /* tx NULL: 0xFF out; rx NULL: ignored */
void fk_spi_close(void);
```

Lua: `fk.gpio.mode(pin, mode)`, `.write(pin, v)`, `.read(pin)`;
`fk.pwm.start(pin, hz, duty)`, `.duty(pin, d)`, `.stop(pin)`;
`fk.i2c.open(hz)`, `.write(addr, s, nostop)` (the bytes written),
`.read(addr, n, nostop)` (a string or `nil`), `.close()`;
`fk.spi.open(hz, mode)`, `.transfer(s)` (the bytes read back, as a string),
`.close()`.

## The tape input

A cassette's signal, squared by the board: the time between its edges.

```c
int fk_tape_open(void);            /* 0, or -1 (no tape input) */
void fk_tape_close(void);
int fk_tape_read(unsigned *pulses, int n);   /* up to n; each the microseconds between two edges,
                                                bit 31 the level it had (1 high); the number read */
int fk_tape_level(void);           /* the level now */
unsigned fk_tape_lost(void);       /* pulses lost because they were not read in time (1024 are kept) */
```

Lua (`fk.tape`): `open()`, `close()`, `read(n)` returns two arrays, the
durations and the levels, `level()`.

## The network

The ESP-01 running frank-netcard: Wi-Fi, DNS and four sockets. Calls wait for
the module's answer (Ctrl+C still works). The firmware joins the Wi-Fi of the
settings at boot; sockets a program opens close when it ends.

```c
typedef struct {
    int ready, online;      /* the module answers; joined to a network */
    char ssid[33], ip[16];
    int rssi;               /* dBm */
} fk_net_t;
int fk_net_status(fk_net_t *n);        /* 1 when online */
int fk_wifi_scan(char *out, int cap);  /* "ssid,rssi,encryption,channel\n" lines; 0 or -1 */
int fk_wifi_join(const char *ssid, const char *pass);
int fk_wifi_quit(void);
int fk_dns(const char *host, char *ip);   /* ip: 16 bytes */
int fk_sock_open(int type, const char *host, int port);   /* FK_TCP, FK_TLS, FK_UDP; the socket (0..3), or -1 */
int fk_sock_send(int s, const void *buf, int n);          /* bytes sent, or -1 */
int fk_sock_recv(int s, void *buf, int n);                /* bytes now, 0 none yet, -1 closed */
int fk_sock_close(int s);
const char *fk_net_error(void);   /* the module's last error: "CONNECT_FAILED", "DNS_FAILED"... */
/* http:// or https:// into buf: the body's length (the body at the start of buf), the status in *status; -1 */
int fk_http_get(const char *url, void *buf, int cap, int *status);
```

TLS has no certificate check: the module has no room for one.

Lua (`fk.net`): `status()` (a table), `scan()` (a list of
`{ssid, rssi, encryption, channel}`), `join(ssid, pass)`, `quit()`,
`dns(host)`, `open("tcp" | "tls" | "udp", host, port)` (a socket, or `nil` and
the error), `send(s, data)`, `recv(s)` (what has come, maybe `""`; `nil` when
closed and empty), `close(s)`, `get(url)` (the body and the status, or `nil`
and the error).

## Colours

`FK_BLACK` 0, `FK_BLUE` 1, `FK_GREEN` 2, `FK_CYAN` 3, `FK_RED` 4,
`FK_MAGENTA` 5, `FK_BROWN` 6, `FK_GREY` 7, `FK_DARKGREY` 8, `FK_LIGHTBLUE` 9,
`FK_LIGHTGREEN` 10, `FK_LIGHTCYAN` 11, `FK_LIGHTRED` 12, `FK_PINK` 13,
`FK_YELLOW` 14, `FK_WHITE` 15. `FK_ATTR(fg, bg)` makes an attribute.

## The C library

Programs see a C library whose files are on the card, whose `printf` writes to
the screen (UTF-8) and whose memory is given back when they end. The headers
are built into the firmware (`rom:/include`, from `src/cc/include`) and are
the same for `tools/fkcc` on a PC.

| Header | What |
|---|---|
| `<stdio.h>` | `printf` and the `v`/`s`/`sn`/`f` forms, `puts`, `putchar`, `fputs`, `fputc`, `getchar`, `fgetc`, `ungetc`, `fgets`, `fopen`, `fclose`, `fread`, `fwrite`, `fseek`, `ftell`, `rewind`, `feof`, `ferror`, `fflush`, `remove`, `rename`, `sscanf`, `vsscanf`; `stdin` is the keyboard, `stdout` and `stderr` the screen |
| `<stdlib.h>` | `malloc`, `calloc`, `realloc`, `free`, `exit`, `abort`, `atoi`, `atol`, `atoll`, `atof`, `strtol`, `strtoul`, `strtoll`, `strtoull`, `strtod`, `strtof`, `abs`, `labs`, `llabs`, `rand`, `srand`, `qsort`, `bsearch` |
| `<string.h>`, `<strings.h>` | `mem*`, `str*` (`strdup`, `strtok`, `strcasecmp`, `strncasecmp`...) |
| `<math.h>` | the double functions (in software) and the float ones (on the FPU) |
| `<setjmp.h>` | `setjmp`, `longjmp` |
| `<time.h>` | `time` (the RTC), `clock` |
| `<unistd.h>`, `<sys/stat.h>`, `<dirent.h>` | `sleep`, `usleep`, `access`, `unlink`, `rmdir`, `stat`, `mkdir`, `opendir`, `readdir`, `closedir` |
| `<cJSON.h>` | Dave Gamble's cJSON, all of it: `cJSON_Parse`, `cJSON_Print`, `cJSON_GetObjectItem`, `cJSON_Create*`, `cJSON_Add*`, `cJSON_Delete`... (its memory on the program's heap) |
| `<re.h>` | tiny-regex-c: `re_compile`, `re_matchp`, `re_match` (`. ^ $ * + ? [] [^] \s \S \w \W \d \D`; no groups; `?` takes the least) |
| also | `<ctype.h>`, `<stdint.h>`, `<inttypes.h>`, `<stdbool.h>`, `<stdarg.h>`, `<stddef.h>`, `<limits.h>`, `<float.h>`, `<errno.h>`, `<assert.h>`, `<fcntl.h>` |

Lua has the JSON part as `fk.json.decode(text)` (a table) and
`fk.json.encode(value [, pretty])`. `examples/json.c` uses both libraries.

Paths are on the card, `/` its root, relative ones from the directory the
program was started in; up to eight files open at a time. `malloc` takes
PSRAM (several MB), and all of it comes back when the program ends.
