# Test setting an asyncio.ThreadSafeFlag from another thread, while the asyncio
# loop waits for it. The thread doesn't do anything that would generate an
# interrupt or event, so the waiting side must not sleep until the next one.
# requires: async

import time
import _thread
import micropython

try:
    import asyncio

    asyncio.ThreadSafeFlag
except (ImportError, AttributeError):
    print("SKIP")
    raise SystemExit


# This function must always use the bytecode emitter so the VM can bounce the
# GIL while it runs.
@micropython.bytecode
def spin(ms):
    t = time.ticks_ms()
    while time.ticks_diff(time.ticks_ms(), t) < ms:
        pass


def set_and_exit(flag):
    spin(100)
    flag.set()


def set_and_spin(flag):
    spin(100)
    flag.set()
    spin(1500)
    done.release()


async def wait(fn, flag):
    _thread.start_new_thread(fn, (flag,))
    try:
        await asyncio.wait_for_ms(flag.wait(), 1000)
        print(fn.__name__, "woke")
    except asyncio.TimeoutError:
        print(fn.__name__, "timeout")


done = _thread.allocate_lock()


async def main():
    flag = asyncio.ThreadSafeFlag()
    await wait(set_and_exit, flag)
    await asyncio.sleep_ms(100)
    done.acquire()
    await wait(set_and_spin, flag)
    # Wait for the thread to finish.
    done.acquire()


asyncio.run(main())
