# An error in f (line 3), called from line 5: the IDE shows it and goes there
def f(x)
    return 10 / x
end
for v: [5, 2, 0] print(f(v)) end
