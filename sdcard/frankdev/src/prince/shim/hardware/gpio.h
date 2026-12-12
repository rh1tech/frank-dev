#pragma once
/* frank-prince blinked the board's LED: here nothing */
#define gpio_init(p) ((void)(p))
#define gpio_set_dir(p, o) ((void)(p), (void)(o))
#define gpio_put(p, v) ((void)(p), (void)(v))
#define gpio_get(p) ((void)(p), 0)
#define GPIO_OUT 1
