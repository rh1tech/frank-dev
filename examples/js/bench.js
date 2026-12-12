// The languages' benchmark: a sieve of 8190, ten times
const t = Date.now();
let count = 0;
for (let r = 0; r < 10; r++) {
  const flags = new Uint8Array(8191);
  count = 0;
  for (let i = 2; i < 8191; i++) {
    if (!flags[i]) {
      count++;
      for (let k = i + i; k < 8191; k += i) flags[k] = 1;
    }
  }
}
console.log("primes:", count, ",", Date.now() - t, "ms");
