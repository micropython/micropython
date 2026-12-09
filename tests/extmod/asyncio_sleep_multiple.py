# Test creating more than one sleep awaitable before awaiting them.
# requires: async float

try:
    import asyncio
except ImportError:
    print("SKIP")
    raise SystemExit

try:
    from time import ticks_ms, ticks_diff
except ImportError:
    from time import monotonic

    def ticks_ms():
        return int(monotonic() * 1000)

    def ticks_diff(a, b):
        return a - b


async def main():
    t0 = ticks_ms()

    # Create two sleep objects before awaiting either of them.
    a = asyncio.sleep(0.2)
    b = asyncio.sleep(0.05)
    await b
    print("b done", 30 <= ticks_diff(ticks_ms(), t0) < 150)
    await a
    print("a done", ticks_diff(ticks_ms(), t0) >= 180)

    # Create a sleep object, never await it, then sleep normally.
    t0 = ticks_ms()
    c = asyncio.sleep(0.2)
    await asyncio.sleep(0.05)
    print("sleep done", 30 <= ticks_diff(ticks_ms(), t0) < 150)
    del c


asyncio.run(main())
