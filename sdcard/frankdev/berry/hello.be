# Berry on frank-dev: hello
import string
import math
print("Hello from Berry on frank-dev!")
var squares = []
for i: 1 .. 10 squares.push(i * i) end
print("squares:", squares)
var count = {}
var word = "mississippi"
for i: 0 .. size(word) - 1
    var c = word[i]
    count[c] = count.find(c, 0) + 1
end
print("letters:", count)
def fact(n) return n < 2 ? 1 : n * fact(n - 1) end
print("20! =", fact(20))
class Circle
    var r
    def init(r) self.r = r end
    def area() return math.pi * self.r * self.r end
end
print("a circle's area:", Circle(2).area())
print(string.format("2**0.5 = %.6f", math.sqrt(2)))
print("Привет, мир (UTF-8)")
