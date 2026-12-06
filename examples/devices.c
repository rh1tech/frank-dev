/* devices.c: the board's clock, the pads, the mouse, a beep, and the
 * expansion header (GPIO 31-35): a pin toggled and read back, PWM, an I2C
 * scan (SDA 34, SCL 35) and an SPI transfer (SCK 34, MOSI 35, MISO 32). */
#include <fk.h>
#include <stdio.h>

int main(void) {
    fk_time_t t;
    if (fk_rtc_get(&t) == 0)
        printf("clock: %04d-%02d-%02d %02d:%02d:%02d\n", t.year, t.mon, t.day, t.hour, t.min, t.sec);
    else
        printf("clock: no valid time\n");
    printf("pads: %04x %04x\n", fk_pad(0), fk_pad(1));
    int dx, dy, w, b;
    printf("mouse: %s\n", fk_mouse(&dx, &dy, &w, &b) ? "moved" : "still (or none)");

    printf("beep: 440 Hz, then 880 Hz\n");
    fk_beep(440, 200);
    fk_beep(880, 200);

    printf("gpio 30 (not on the header): %d\n", fk_gpio_mode(30, FK_GPIO_OUT));
    if (fk_gpio_mode(31, FK_GPIO_OUT) == 0 && fk_gpio_mode(33, FK_GPIO_PULLUP) == 0) {
        fk_gpio_write(31, 1);
        printf("gpio 31 out high; gpio 33 with a pull-up reads %d\n", fk_gpio_read(33));
        fk_gpio_mode(33, FK_GPIO_PULLDOWN);
        printf("gpio 33 with a pull-down reads %d\n", fk_gpio_read(33));
    }
    printf("pwm on 32 at 1 kHz, 25%%: %d\n", fk_pwm_start(32, 1000, 250));
    fk_sleep_ms(100);
    fk_pwm_stop(32);

    if (fk_i2c_open(100000) == 0) {
        printf("i2c:");
        int found = 0;
        for (int a = 0x08; a < 0x78; a++) {
            unsigned char x;
            if (fk_i2c_read(a, &x, 1, 0) == 1) printf(" %02x", a), found++;
        }
        printf(found ? "\n" : " nothing answers\n");
        fk_i2c_close();
    }
    printf("spi on 34/35 while i2c is closed: %d\n", fk_spi_open(1000000, 0));
    unsigned char out[4] = {0x9F, 0, 0, 0}, in[4] = {0};
    fk_spi_transfer(out, in, 4);
    printf("spi: in %02x %02x %02x %02x (MISO floating)\n", in[0], in[1], in[2], in[3]);
    printf("i2c while spi has 34/35: %d\n", fk_i2c_open(100000));
    fk_spi_close();
    return 0;
}
