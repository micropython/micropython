# Test machine.Pin configured in Pin.OPEN_DRAIN mode.
#
# IMPORTANT: This test requires hardware connections.
#
# requires: target-wiring

try:
    from machine import Pin
except ImportError:
    print("SKIP")
    raise SystemExit

if not hasattr(Pin, "OPEN_DRAIN"):
    print("SKIP")
    raise SystemExit

import sys
import unittest

try:
    from target_wiring import pin_loopback_pins
except:
    from target_wiring import pwm_loopback_pins as pin_loopback_pins


class TestBase:
    @classmethod
    def setUpClass(cls):
        print("set up pins:", cls.p0_name, cls.p1_name)
        cls.p0 = Pin(cls.p0_name)
        cls.p1 = Pin(cls.p1_name)

    def tearDown(self):
        self.p0.init(Pin.IN)
        self.p1.init(Pin.IN)

    def test_open_drain_pulled_up(self):
        self.p0.init(Pin.OPEN_DRAIN, None)
        self.p1.init(Pin.IN, Pin.PULL_UP)
        for _ in range(4):
            self.p0(1)
            self.assertEqual(self.p0(), 1)
            self.assertEqual(self.p1(), 1)
            self.p0(0)
            self.assertEqual(self.p0(), 0)
            self.assertEqual(self.p1(), 0)

    # RP2350-E9: a pad with its input enabled leaks enough current to hold a
    # line high against the internal pull-down, once it has been driven high.
    @unittest.skipIf("RP2350" in sys.implementation._machine, "RP2350-E9")
    def test_open_drain_pulled_down(self):
        self.p0.init(Pin.OPEN_DRAIN, None)
        self.p1.init(Pin.IN, Pin.PULL_DOWN)
        for _ in range(4):
            self.p0(1)
            self.assertEqual(self.p0(), 0)
            self.assertEqual(self.p1(), 0)
            self.p0(0)
            self.assertEqual(self.p0(), 0)
            self.assertEqual(self.p1(), 0)

    def test_open_drain_out(self):
        self.p0.init(Pin.OPEN_DRAIN, Pin.PULL_UP)
        self.p1.init(Pin.IN, Pin.PULL_UP)
        for _ in range(4):
            self.p0(1)
            self.assertEqual(self.p0(), 1)
            self.assertEqual(self.p1(), 1)
            self.p0(0)
            self.assertEqual(self.p0(), 0)
            self.assertEqual(self.p1(), 0)

    def test_open_drain_in(self):
        self.p0.init(Pin.OUT, None)
        self.p1.init(Pin.OPEN_DRAIN, Pin.PULL_UP, value=1)
        for _ in range(4):
            self.p0(1)
            self.assertEqual(self.p0(), 1)
            self.assertEqual(self.p1(), 1)
            self.p0(0)
            self.assertEqual(self.p0(), 0)
            self.assertEqual(self.p1(), 0)

    def test_open_drain_pair(self):
        self.p0.init(Pin.OPEN_DRAIN, Pin.PULL_UP)
        self.p1.init(Pin.OPEN_DRAIN, Pin.PULL_UP)
        for _ in range(4):
            self.p0(1)
            self.p1(1)
            self.assertEqual(self.p0(), 1)
            self.assertEqual(self.p1(), 1)
            self.p0(0)
            self.p1(1)
            self.assertEqual(self.p0(), 0)
            self.assertEqual(self.p1(), 0)
            self.p0(1)
            self.p1(0)
            self.assertEqual(self.p0(), 0)
            self.assertEqual(self.p1(), 0)
            self.p0(0)
            self.p1(0)
            self.assertEqual(self.p0(), 0)
            self.assertEqual(self.p1(), 0)


# Generate test classes, one for each set of pins to test.
for p0_name, p1_name in pin_loopback_pins:
    cls_name = "Test_{}_{}".format(p0_name, p1_name)
    globals()[cls_name] = type(
        cls_name, (TestBase, unittest.TestCase), {"p0_name": p0_name, "p1_name": p1_name}
    )

if __name__ == "__main__":
    unittest.main()
