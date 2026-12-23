# test re.sub with an empty match on a multi-byte character

try:
    import re
except ImportError:
    print("SKIP")
    raise SystemExit

try:
    re.sub
except AttributeError:
    print("SKIP")
    raise SystemExit

print(re.sub("x|", "-", "\u00b5"))
print(re.sub("x*", "-", "a\u2764b"))
