print(() == ())
print(() > ())
print(() < ())
print(() == (1,))
print((1,) == ())
print(() > (1,))
print((1,) > ())
print(() < (1,))
print((1,) < ())
print(() >= (1,))
print((1,) >= ())
print(() <= (1,))
print((1,) <= ())

print((1,) == (1,))
print((1,) != (1,))
print((1,) == (2,))
print((1,) == (1, 0,))

print((1,) > (1,))
print((1,) > (2,))
print((2,) > (1,))
print((1, 0,) > (1,))
print((1, -1,) > (1,))
print((1,) > (1, 0,))
print((1,) > (1, -1,))

print((1,) < (1,))
print((2,) < (1,))
print((1,) < (2,))
print((1,) < (1, 0,))
print((1,) < (1, -1,))
print((1, 0,) < (1,))
print((1, -1,) < (1,))

print((1,) >= (1,))
print((1,) >= (2,))
print((2,) >= (1,))
print((1, 0,) >= (1,))
print((1, -1,) >= (1,))
print((1,) >= (1, 0,))
print((1,) >= (1, -1,))

print((1,) <= (1,))
print((2,) <= (1,))
print((1,) <= (2,))
print((1,) <= (1, 0,))
print((1,) <= (1, -1,))
print((1, 0,) <= (1,))
print((1, -1,) <= (1,))

print((10, 0) > (1, 1))
print((10, 0) < (1, 1))
print((0, 0, 10, 0) > (0, 0, 1, 1))
print((0, 0, 10, 0) < (0, 0, 1, 1))


print(() == {})
print(() != {})
print((1,) == [1])

try:
    print(() < {})
except TypeError:
    print("TypeError")


class A:
    def __init__(self, val):
        self.val = val

    def __lt__(self, other):
        print("A lt", self.val, other.val)
        return self.val < other.val


print((A(0),) < (A(1),))
print((A(1),) < (A(0),))
print((A(0),) < (A(0),))
a0 = A(0)
print((a0,) == (a0,))
print((a0,) < (a0, A(1)))
print((a0, A(1)) < (a0,))

try:
    print((A(0),) <= (A(1),))
except TypeError:
    print("TypeError")

try:
    print((A(0),) >= (A(1),))
except TypeError:
    print("TypeError")
