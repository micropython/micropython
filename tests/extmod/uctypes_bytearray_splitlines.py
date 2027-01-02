# Test that splitlines doesn't read past the end of a bytearray.
# requires: bytearray

try:
    import uctypes

    bytearray.splitlines
except (ImportError, AttributeError):
    print("SKIP")
    raise SystemExit

data = bytearray(b"a\r\n")

# Make a bytearray covering only the first two bytes, so the "\n" is past its end.
b = uctypes.bytearray_at(uctypes.addressof(data), 2)
print(b.splitlines())
print(b.splitlines(True))
