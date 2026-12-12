// The languages' benchmark: a sieve of 8190, ten times
import "fk" for Fk
var t = Fk.time_us()
var count = 0
for (r in 1..10) {
  var flags = List.filled(8191, true)
  count = 0
  for (i in 2...8191) {
    if (flags[i]) {
      count = count + 1
      var k = i + i
      while (k < 8191) {
        flags[k] = false
        k = k + i
      }
    }
  }
}
System.print("primes: %(count), %(((Fk.time_us() - t) / 1000).floor) ms")
