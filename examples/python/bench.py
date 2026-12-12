# The languages' benchmark: a sieve of 8190, ten times
import time
t = time.ticks_ms()
for r in range(10):
    flags = bytearray(8191)
    count = 0
    for i in range(2, 8191):
        if not flags[i]:
            count += 1
            for k in range(i + i, 8191, i):
                flags[k] = 1
print("primes:", count, ",", time.ticks_diff(time.ticks_ms(), t), "ms")
