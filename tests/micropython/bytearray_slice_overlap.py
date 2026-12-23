# Test growing bytearray slice assignment from an overlapping memoryview.
# requires: bytearray slice
try:
    memoryview
except NameError:
    print("SKIP")
    raise SystemExit

ba = bytearray(b"abcdefgh")
mv = memoryview(ba)[1:7]
ba[0:1] = mv
print(ba)
