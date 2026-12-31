# test builtin divmod
# requires: int-big

try:
    divmod(1 << 65, 0)
except ZeroDivisionError:
    print("ZeroDivisionError")

# bignum
l = (1 << 65) + 123
print(divmod(3, l))
print(divmod(l, 5))
print(divmod(l + 3, l))
print(divmod(l * 20, l + 2))

# the quotient of two small ints may not fit in a small int
import sys

if hasattr(sys, "maxsize"):
    x = -(sys.maxsize >> 1) - 1
    print(divmod(x, -1) == (-x, 0))
else:
    print(True)  # No maxsize property in this config
