# The languages' benchmark: a sieve of 8190, ten times
set t [fk::time_us]
for {set r 0} {$r < 10} {incr r} {
    set flags [lrepeat 8191 0]
    set count 0
    for {set i 2} {$i < 8191} {incr i} {
        if {![lindex $flags $i]} {
            incr count
            for {set k [expr {$i + $i}]} {$k < 8191} {incr k $i} { lset flags $k 1 }
        }
    }
}
puts "primes: $count, [expr {([fk::time_us] - $t) / 1000}] ms"
