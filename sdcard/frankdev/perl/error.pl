# An error in f (line 4), called from line 6: the IDE shows it and goes there
use strict;
use warnings;
sub f { my $x = shift; return 10 / $x }
my @values = (5, 2, 0);
print f($_), "\n" for @values;
