# Target wiring for zephyr rpi_pico2.
#
# Connect:
# - GPIO0 to GPIO1
# - GPIO4 to GPIO6
# - GPIO5 to GPIO7

from machine import Pin

uart_loopback_args = ("uart0",)  # on gpio0/gpio1
uart_loopback_kwargs = {}

spi_standalone_args_list = [("spi0",), ("spi1",)]

i2c_loopback_controller_kwargs = {"scl": Pin(("gpio0", 5)), "sda": Pin(("gpio0", 4))}
i2c_loopback_target_args = ("i2c1",)  # on gpio7/gpio6
i2c_loopback_target_kwargs = {}
