// Java on frank-dev: miniJVM runs the class (javac on a PC: examples/java/build.sh)
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

public class Hello {
    interface Shape { double area(); }
    static class Circle implements Shape {
        final double r;
        Circle(double r) { this.r = r; }
        public double area() { return Math.PI * r * r; }
    }

    public static void main(String[] args) {
        System.out.println("Hello from Java on frank-dev!");
        List<Integer> squares = new ArrayList<>();
        for (int i = 1; i <= 10; i++) squares.add(i * i);
        System.out.println("squares: " + squares);
        Map<String, Integer> letters = new HashMap<>();
        for (String w : new String[] {"apple", "pear", "plum"}) letters.put(w, w.length());
        System.out.println("letters: " + letters);
        Shape s = new Circle(2);
        System.out.println("a circle's area: " + s.area());
        StringBuilder sb = new StringBuilder();
        for (char c = 'a'; c <= 'z'; c++) sb.append(c);
        System.out.println(sb.reverse());
        long f = 1;
        for (int i = 2; i <= 20; i++) f *= i;
        System.out.println("20! = " + f);
        System.out.println("args: " + args.length);
    }
}
