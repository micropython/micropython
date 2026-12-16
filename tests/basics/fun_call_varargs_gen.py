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
