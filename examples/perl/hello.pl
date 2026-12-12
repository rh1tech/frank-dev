# Perl on frank-dev: hello
use strict;
use warnings;
print "Hello from Perl $^V on frank-dev!\n";
my @squares = map { $_ * $_ } 1 .. 10;
print "squares: @squares\n";
my %count;
$count{$_}++ for split //, "mississippi";
print join(", ", map { "$_=$count{$_}" } sort keys %count), "\n";
my $text = "The quick brown fox jumps over the lazy dog";
my @long = grep { length > 4 } split / /, $text;
print "long words: @long\n";
(my $title = $text) =~ s/(\w+)/\u$1/g;
print "$title\n";
printf "2**0.5 = %.6f, 2**64 = %s\n", sqrt(2), 2**64;
print "Привет, мир (UTF-8)\n";
