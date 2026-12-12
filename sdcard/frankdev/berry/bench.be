# The languages' benchmark: a sieve of 8190, ten times
import fk
var t = fk.time_us()
var count = 0
for r: 1 .. 10
    var flags = []
    flags.resize(8191)
    count = 0
    var i = 2
    while i < 8191
        if !flags[i]
            count += 1
            var k = i + i
            while k < 8191
                flags[k] = true
                k += i
            end
        end
        i += 1
    end
end
print("primes:", count, ",", (fk.time_us() - t) / 1000, "ms")
