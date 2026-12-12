# MicroPython on frank-dev: hello
import sys, os, time, fk
print("Hello from MicroPython", sys.version, "on", sys.platform)
print("2**100 =", 2 ** 100)
print([x * x for x in range(10)])
print("Привет, мир (UTF-8)")
print("time:", time.localtime()[:6])
print("files here:", sorted(os.listdir())[:6])
with open("/frankdev/tmp_py.txt", "w") as f:
    f.write("written by Python\n")
with open("/frankdev/tmp_py.txt") as f:
    print(f.read().strip())
os.remove("/frankdev/tmp_py.txt")
fk.beep(660, 80)
print("fk.text:", fk.text.cols(), "x", fk.text.rows())
