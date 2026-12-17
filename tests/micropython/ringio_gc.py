# test that RingIO keeps its buffer object alive
# requires: bytearray slice

try:
    import micropython, gc

    micropython.RingIO
    memoryview
except (ImportError, AttributeError, NameError):
    print("SKIP")
    raise SystemExit


def make():
    # use a slice so the buffer pointer is not at the start of an allocation
    return micropython.RingIO(memoryview(bytearray(256))[64:])


rb = make()
for i in range(32):
    x = [0] * 8
gc.collect()
victims = [bytearray(b"v" * 200) for _ in range(16)]
print(rb.write(b"A" * 150))
print(all(v == b"v" * 200 for v in victims))
print(rb.read() == b"A" * 150)
