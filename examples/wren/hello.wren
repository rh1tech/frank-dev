// Wren on frank-dev: hello
import "fk" for Fk, Text
System.print("Hello from Wren on frank-dev!")
class Point {
  construct new(x, y) {
    _x = x
    _y = y
  }
  +(o) { Point.new(_x + o.x, _y + o.y) }
  x { _x }
  y { _y }
  toString { "(%(_x), %(_y))" }
}
System.print("a point: %(Point.new(1, 2) + Point.new(3, 4))")
var squares = (1..10).map {|i| i * i }.toList
System.print("squares: %(squares)")
var fib = Fiber.new {
  var a = 0
  var b = 1
  while (true) {
    Fiber.yield(a)
    var t = a + b
    a = b
    b = t
  }
}
System.print("fibonacci: %((1..12).map {|i| fib.call() }.toList)")
System.print("Привет, мир (UTF-8)")
System.print("text screen: %(Text.cols()) x %(Text.rows())")
Fk.beep(660, 80)
