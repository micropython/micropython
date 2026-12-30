# Test that a module can be imported after an import that ran out of memory.

try:
    import micropython

    micropython.heap_lock
except (ImportError, AttributeError):
    print("SKIP")
    raise SystemExit

micropython.heap_lock()
try:
    import import1b
except MemoryError:
    print("MemoryError")
micropython.heap_unlock()

import import1b

print(import1b.var)
