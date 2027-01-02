# Test unpacking a generator alongside kwargs and additional star args.
def f(*a, **k):
    return len(a), len(k)


print(f(*(x for x in range(5)), a=1, b=2, c=3))
print(f(*(x for x in range(8)), *[1, 2, 3, 4, 5, 6, 7, 8]))

# A dict passed as ** that grows while a generator in * is consumed.
d = {"a": 1}


def g():
    for i in range(20):
        d["k" + str(i)] = i
        yield i


n_args, n_kw = f(*g(), **d)
print(n_args, n_kw > 0)


# A mapping that is not a dict, with many keys, followed by keyword arguments.
class M:
    def keys(self):
        return ["m" + str(i) for i in range(20)]

    def __getitem__(self, k):
        return k


print(f(**M(), x=1))
print(f(1, *(i for i in range(10)), 2, 3, **M(), x=1, y=2))


# An object whose __len__ is wrong, which must only be used as a hint.
class L:
    def __init__(self, n):
        self.n = n

    def __len__(self):
        return self.n

    def __iter__(self):
        return iter(range(20))


print(f(*L(0), *[1, 2, 3, 4], a=1))
print(f(1, *L(1), 2, *[1, 2, 3, 4], b=1, **{"c": 2, "d": 3}))
print(f(*L(50), 1, a=1))
