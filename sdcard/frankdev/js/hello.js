// QuickJS on frank-dev: hello
print("Hello from QuickJS on frank-dev!");
console.log("2 ** 64 =", 2n ** 64n);
const squares = [...Array(10).keys()].map(x => x * x);
console.log("squares:", JSON.stringify(squares));
class Point { constructor(x, y) { this.x = x; this.y = y; } toString() { return `(${this.x}, ${this.y})`; } }
console.log("a point:", String(new Point(3, 4)));
console.log("Привет, мир (UTF-8)", "😀".length);
console.log("date:", new Date().toISOString());
console.log("regexp:", "frank-dev 2026".match(/(\w+)-(\w+) (\d+)/).slice(1).join(" | "));
fs.write("/frankdev/tmp_js.txt", "written by JS\n");
console.log(fs.read("/frankdev/tmp_js.txt").trim(), fs.remove("/frankdev/tmp_js.txt"));
console.log("text screen:", fk.text.cols(), "x", fk.text.rows());
setTimeout(() => console.log("a timer, 300 ms later"), 300);
Promise.resolve(42).then(v => console.log("a promise:", v));
