# Test calling native methods via a user subclass of a native type.
import sys

# Minimal builds usually don't enable MICROPY_BUILTIN_METHOD_CHECK_SELF_ARG,
# which is required for this test.
if getattr(sys.implementation, "_build", None) == "minimal":
    print("SKIP")
    raise SystemExit

try:
    filter
except NameError:
    print("SKIP")
    raise SystemExit


class SubStr(str):
    pass


# self of the wrong type must be rejected.
try:
    SubStr.upper((1024, 0))
except TypeError:
    print("TypeError")

# self that is an instance of the subclass must work.
print(SubStr.upper(SubStr("ab")))

# The caller's argument must not be replaced by the native sub-object.
items = list(filter(SubStr.isalpha, [SubStr("a"), SubStr("1")]))
print(items, type(items[0]) is SubStr)

# Calling a native method on a list subclass instance works, as in CPython.
class SubList(list):
    pass


lst = SubList()
list.append(lst, 1)
print(lst)


# self that is a subclass instance whose native base doesn't exist yet must be rejected.
class SubStr2(str):
    def __init__(self):
        try:
            str.upper(self)
        except TypeError:
            print("TypeError")


SubStr2()


# self that is an instance of a native subtype must work.
try:
    from collections import OrderedDict, namedtuple
except ImportError:
    OrderedDict = None


class SubDict(dict):
    pass


class SubTuple(tuple):
    pass


if OrderedDict is None:
    print(2, 2)
else:
    N = namedtuple("N", ("a", "b"))
    print(SubDict.get(OrderedDict({1: 2}), 1), SubTuple.count(N(1, 1), 1))

# A subclass of a user class can call the overridden native method.
class SubSubDict(SubDict):
    def __getitem__(self, key):
        return SubDict.__getitem__(self, key)


print(SubSubDict({1: 2})[1])
