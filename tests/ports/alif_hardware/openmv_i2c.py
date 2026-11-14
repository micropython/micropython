# MIT license; Copyright (c) 2026 OpenMV LLC.
#
# Test the I2C devices on OPENMV_AE3.

import sys

if sys.implementation._build != "OPENMV_AE3":
    print("SKIP")
    raise SystemExit

import time
import unittest
from machine import I2C, Pin

# VL53L5CX or VL53L8CX time-of-flight sensor on I2C3, powered by P5_6.
TOF_I2C_ID = 3
TOF_ADDR = 0x29
TOF_POWER_PIN = "P5_6"

# ToF ID registers, selected by writing 0 to the page register.  Both parts
# have the same device ID, the revision ID is 0x02 for the VL53L5CX and 0x0C
# for the VL53L8CX.
TOF_PAGE_REG = 0x7FFF
TOF_DEVICE_ID = 0xF0
TOF_REVISION_IDS = (0x02, 0x0C)


class TestI2C(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        Pin(TOF_POWER_PIN, Pin.OUT, value=1)
        time.sleep_ms(10)
        cls.i2c = I2C(TOF_I2C_ID, freq=400_000)

    def test_scan(self):
        self.assertIn(TOF_ADDR, self.i2c.scan())

    def test_tof_id(self):
        i2c = self.i2c
        i2c.writeto_mem(TOF_ADDR, TOF_PAGE_REG, b"\x00", addrsize=16)
        ids = i2c.readfrom_mem(TOF_ADDR, 0, 2, addrsize=16)
        i2c.writeto_mem(TOF_ADDR, TOF_PAGE_REG, b"\x02", addrsize=16)
        self.assertEqual(ids[0], TOF_DEVICE_ID)
        self.assertIn(ids[1], TOF_REVISION_IDS)


if __name__ == "__main__":
    unittest.main()
