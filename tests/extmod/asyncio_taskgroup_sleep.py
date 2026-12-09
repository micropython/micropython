# Test passing bare sleep awaitables to TaskGroup.create_task.
# requires: async float

try:
    import asyncio

    asyncio.TaskGroup
except (ImportError, AttributeError):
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
    # Both sleep objects are created before either of them is awaited.
    async with asyncio.TaskGroup() as tg:
        tg.create_task(asyncio.sleep(0.2))
        tg.create_task(asyncio.sleep(0.1))
    print("done", ticks_diff(ticks_ms(), t0) >= 180)


asyncio.run(main())
