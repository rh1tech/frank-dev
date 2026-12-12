// Graphics through the package fk: a starfield, 320x240 in 256 colours
import fk.Fk;
import fk.Gfx;
import java.util.Random;

public class Stars {
    public static void main(String[] args) {
        Random rnd = new Random();
        Gfx.open(320, 240, 8);
        for (int i = 0; i < 64; i++) Gfx.palette(i, i * 4 * 65793);
        double[][] stars = new double[150][3];
        for (double[] s : stars) {
            s[0] = rnd.nextDouble() * 2 - 1;
            s[1] = rnd.nextDouble() * 2 - 1;
            s[2] = 0.1 + rnd.nextDouble() * 0.9;
        }
        while (Fk.key() == null) {
            Gfx.clear(0);
            for (double[] s : stars) {
                s[2] -= 0.01;
                if (s[2] <= 0.01) s[2] = 1;
                int x = (int) (160 + s[0] / s[2] * 80);
                int y = (int) (120 + s[1] / s[2] * 80);
                Gfx.fill(x, y, 2, 2, (int) (63 - s[2] * 60));
            }
            Gfx.text(4, 4, "Java: a key ends", 63, -1);
            Gfx.vsync();
        }
        Gfx.close();
    }
}
