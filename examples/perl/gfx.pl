# Graphics through the package FK: 320x240, 256 colours
use strict;
use warnings;
use FK;
FK::Gfx::open(320, 240, 8);
FK::Gfx::palette($_, ($_ * 4) << 16 | (255 - $_ * 4)) for 0 .. 63;
for (my $r = 120; $r > 0; $r -= 4) {
    FK::Gfx::disc(160, 120, $r, int($r / 2) % 64);
}
for (my $a = 0; $a < 360; $a += 10) {
    my $t = $a * 3.14159265 / 180;
    FK::Gfx::line(160, 120, 160 + int(110 * cos $t), 120 + int(110 * sin $t), 255);
}
FK::Gfx::text(8, 8, "Perl + FK::Gfx", 255, -1);
FK::key_wait();
FK::Gfx::close();
