# Test ffi.as_bytearray() and ffi.func() reject a non-int address.

try:
    import ffi
except ImportError:
    print("SKIP")
    raise SystemExit

try:
    ffi.as_bytearray("abc", 4)
except TypeError:
    print("TypeError")

try:
    ffi.func("v", "abc", "")
except TypeError:
    print("TypeError")
