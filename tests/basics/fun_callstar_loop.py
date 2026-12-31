# Test repeated *args/**kwargs function and method calls in a loop.
# With stackless + pystack, the prepared args array must not leak on pystack.


def f(a, b, c):
    return a


def f0():
    return 1


class C:
    def m(self, a, b, c):
        return a

    def m0(self):
        return 1


t = (1, 2, 3)
d = {"a": 1, "b": 2, "c": 3}
d_kw = {"b": 2, "c": 3}
empty = ()
o = C()

for i in range(1500):
    assert f(*t) == 1
    assert f(**d) == 1
    assert f(*(1,), **d_kw) == 1
    assert f0(*empty) == 1
    assert o.m(*t) == 1
    assert o.m(**d) == 1
    assert o.m(*(1,), **d_kw) == 1
    assert o.m0(*empty) == 1

# Also check calls that fail during callee argument binding.
for i in range(1000):
    try:
        f(*t, 4)
    except TypeError:
        pass
    try:
        o.m(*t, 4)
    except TypeError:
        pass

# Check unpacked objects produced by a generator remain valid.
for i in range(100):
    assert f(*(x for x in ([i], [i + 1], [i + 2]))) == [i]

print("ok")
