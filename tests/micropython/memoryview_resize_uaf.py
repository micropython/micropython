# Test that resizing a bytearray/array keeps the buffer of an existing memoryview valid.
# (CPython raises BufferError instead, so this test needs a .exp file.)
# requires: bytearray slice
try:
    memoryview
    import array
except (NameError, ImportError):
    print("SKIP")
    raise SystemExit

import gc

ba = bytearray(b"0123456789abcdef")
mv = memoryview(ba)
ba.extend(b"A" * 256)
gc.collect()
reuse = [bytearray(b"X" * 16) for _ in range(32)]
print(bytes(mv))
print(ba[:16], len(ba))

a = array.array("i", [1, 2, 3, 4])
mv = memoryview(a)
a.extend(range(100))
gc.collect()
reuse = [bytearray(b"X" * 16) for _ in range(32)]
print(list(mv))
print(list(a[:6]), len(a))

# A failed resize must not lose track of the memoryview.
import micropython

ba = bytearray(b"0123456789abcdef")
mv = memoryview(ba)
data = b"A" * 256
if hasattr(micropython, "heap_lock"):
    micropython.heap_lock()
    try:
        ba.extend(data)
    except MemoryError:
        pass
    finally:
        micropython.heap_unlock()
ba.extend(b"B" * 256)
gc.collect()
reuse = [bytearray(b"X" * 16) for _ in range(32)]
print(bytes(mv))
