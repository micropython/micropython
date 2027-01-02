# Test uctypes.bytearray_at / bytes_at reject non-int addresses.
try:
    import uctypes
except ImportError:
    print("SKIP")
    raise SystemExit

for fn in (uctypes.bytearray_at, uctypes.bytes_at):
    try:
        fn("abc", 4)
    except TypeError:
        print("TypeError")
