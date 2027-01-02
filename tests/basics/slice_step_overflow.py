# Test slice extraction when start + step would overflow mp_int_t.
# requires: int-big slice
import sys

try:
    sys.maxsize
except AttributeError:
    print("SKIP")
    raise SystemExit

print([1, 2, 3, 4][2 : 3 : sys.maxsize - 1])
print([1, 2, 3, 4][2 : 1 : -sys.maxsize + 1])
