# Test machine.mem_backup() function.
# requires: slice

try:
    import machine

    mem = machine.mem_backup()
except (ImportError, AttributeError):
    print("SKIP")
    raise SystemExit

if not (mem.itemsize == 1 and len(mem) >= 4):
    print("SKIP")
    raise SystemExit

mem[0:1] = b"\x11"
print(mem[0:1].hex())
mem[0:3] = b"\x22\x33\x44"
print(mem[0:3].hex())
mem[1:5] = b"\x55\x66\x77\x88"
print(mem[1:5].hex())
