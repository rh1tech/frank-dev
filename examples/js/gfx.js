// Plasma through the frame buffer: fk.gfx.fb() as a Uint8Array, 320x240x8
fk.gfx.open(320, 240, 8);
const info = fk.gfx.info();
for (let i = 0; i < 256; i++) {
  const r = 128 + 127 * Math.sin(i * Math.PI / 32), g = 128 + 127 * Math.sin(i * Math.PI / 64 + 2), b = 128 + 127 * Math.sin(i * Math.PI / 128 + 4);
  fk.gfx.palette(i, (r << 16) | (g << 8) | b);
}
const fb = new Uint8Array(fk.gfx.fb());
let t = 0;
const frame = () => {
  for (let y = 0; y < info.h; y++) {
    const row = y * info.pitch, sy = Math.sin(y / 16 + t);
    for (let x = 0; x < info.w; x++) fb[row + x] = (128 + 64 * Math.sin(x / 20 + t) + 64 * sy) & 255;
  }
  fk.gfx.text(4, 4, "QuickJS plasma - a key ends", 255, 0);
  t += 0.2;
  if (fk.key()) { clearInterval(id); fk.gfx.close(); }
};
const id = setInterval(frame, 1);
