// The languages' benchmark: a sieve of 8190, ten times
import fk.Fk;

public class Bench {
    public static void main(String[] args) {
        long t = Fk.time_us();
        int count = 0;
        for (int r = 0; r < 10; r++) {
            boolean[] flags = new boolean[8191];
            count = 0;
            for (int i = 2; i < 8191; i++) {
                if (!flags[i]) {
                    count++;
                    for (int k = i + i; k < 8191; k += i) flags[k] = true;
                }
            }
        }
        System.out.println("primes: " + count + ", " + (Fk.time_us() - t) / 1000 + " ms");
    }
}
