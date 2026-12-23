# Test cyclic container equality hits RuntimeError instead of C stack overflow.
a = []
a.append(a)
b = []
b.append(b)
try:
    a == b
except RuntimeError:
    print("RuntimeError")
