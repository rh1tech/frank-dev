# The languages' benchmark: a sieve of 8190, ten times
use strict;
use warnings;
my $t = FK::time_us();
my $count;
for (1 .. 10) {
    my @flags = (0) x 8191;
    $count = 0;
    for my $i (2 .. 8190) {
        next if $flags[$i];
        $count++;
        for (my $k = $i + $i; $k < 8191; $k += $i) { $flags[$k] = 1 }
    }
}
printf "primes: %d, %d ms\n", $count, (FK::time_us() - $t) / 1000;
