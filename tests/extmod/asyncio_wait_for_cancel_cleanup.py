# Test that a task cancelled while in wait_for() gets only one CancelledError,
# so it can await something in its clean-up code.
# requires: async float

try:
    import asyncio
except ImportError:
    print("SKIP")
    raise SystemExit


async def slow():
    await asyncio.sleep(10)


async def worker():
    try:
        await asyncio.wait_for(slow(), 5)
    except asyncio.CancelledError as er:
        print("worker clean-up start")
        try:
            await asyncio.sleep(0.01)
        except asyncio.CancelledError:
            print("worker clean-up cancelled")
        else:
            print("worker clean-up end")
        raise er


async def main():
    task = asyncio.create_task(worker())
    await asyncio.sleep(0.01)
    task.cancel()
    try:
        await task
    except asyncio.CancelledError:
        print("main got CancelledError")
    # Let any pending task run, to check nothing else gets cancelled.
    await asyncio.sleep(0.02)
    print("main done")


asyncio.run(main())
