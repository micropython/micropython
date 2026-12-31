# Test bytes.count() and bytearray.count() with an int argument.

# Check if bytes.count() is available at all (requires MICROPY_PY_BUILTINS_STR_COUNT).
try:
    bytes.count
except AttributeError:
    print("SKIP")
    raise SystemExit

# Check if int argument is supported (requires MICROPY_PY_BUILTINS_BYTES_COUNT_INT).
try:
    b"".count(0)
except TypeError:
    print("SKIP")
    raise SystemExit

print((b"A" * 32).count(65))
print(b"abc".count(97))
print(b"abc".count(0))
print(bytearray(b"abca").count(97))
print(b"\x00\x01\x00".count(0, 1))

try:
    b"abc".count(256)
except ValueError:
    print("ValueError")

try:
    b"abc".count(-1)
except ValueError:
    print("ValueError")
