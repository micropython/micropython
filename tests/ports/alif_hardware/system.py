# MIT license; Copyright (c) 2026 OpenMV LLC.
#
# Test basic system services: clocks, unique ID (SE services), tick counters,
# soft timers, RTC and backup SRAM.

import machine
import time
import unittest


class TestSystem(unittest.TestCase):
    # Core clock, as configured by the run profile.
    def test_freq(self):
        self.assertIn(machine.freq(), (400_000_000, 160_000_000))

    # Unique ID comes from the SE, it must be stable and not all zeros.
    def test_unique_id(self):
        uid = machine.unique_id()
        self.assertEqual(len(uid), 8)
        self.assertNotEqual(uid, bytes(8))
        self.assertEqual(uid, machine.unique_id())

    # Millisecond and microsecond ticks against sleep.
    def test_ticks_ms(self):
        t0 = time.ticks_ms()
        time.sleep_ms(200)
        dt = time.ticks_diff(time.ticks_ms(), t0)
        self.assertTrue(199 <= dt <= 210, dt)

    def test_ticks_us(self):
        t0 = time.ticks_us()
        time.sleep_us(5000)
        dt = time.ticks_diff(time.ticks_us(), t0)
        self.assertTrue(4990 <= dt <= 6000, dt)

    # ticks_cpu is the cycle counter, so it must advance faster than ticks_us.
    def test_ticks_cpu(self):
        t0 = time.ticks_cpu()
        time.sleep_ms(1)
        dt = time.ticks_diff(time.ticks_cpu(), t0)
        self.assertTrue(dt > 1000, dt)

    # Periodic and one-shot soft timers.
    def test_timer_periodic(self):
        count = 0

        def cb(t):
            nonlocal count
            count += 1

        tim = machine.Timer(mode=machine.Timer.PERIODIC, freq=100, callback=cb)
        time.sleep_ms(500)
        tim.deinit()
        self.assertTrue(45 <= count <= 55, count)

    def test_timer_one_shot(self):
        count = 0

        def cb(t):
            nonlocal count
            count += 1

        machine.Timer(mode=machine.Timer.ONE_SHOT, period=50, callback=cb)
        time.sleep_ms(200)
        self.assertEqual(count, 1)

    # RTC set, then check it advances.
    def test_rtc(self):
        rtc = machine.RTC()
        rtc.datetime((2025, 1, 2, 3, 4, 5, 6, 0))
        time.sleep_ms(2100)
        dt = rtc.datetime()
        self.assertEqual(dt[:6], (2025, 1, 2, 3, 4, 5))
        self.assertIn(dt[6], (8, 9))

    # Backup SRAM is readable and writable.
    def test_mem_backup(self):
        mem = machine.mem_backup()
        old = mem[0]
        mem[0] = 0x12345678
        try:
            self.assertEqual(mem[0], 0x12345678)
        finally:
            mem[0] = old


if __name__ == "__main__":
    unittest.main()
