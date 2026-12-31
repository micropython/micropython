# Regression test for the match object argument to re.sub() being retained
# outside the callback. Note the documented limitation that a re.sub() match
# object is still not useful if retained longer than the callback, but it should
# still be valid memory in this case.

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

match_objs = []
matches = []


def sub_repl(m):
    print(m.group(0))
    match_objs.append(m)
    matches.append(m.group(0))
    return "x"


res = re.sub("a", sub_repl, "a")
print(res)

print(matches[0])

# This is a difference to CPython, the match object's groups
# are no longer present after re.sub() returns (the object shows
# no match.)
print(match_objs[0].group(0))
