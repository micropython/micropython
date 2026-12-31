# Target wiring for zephyr nucleo_wb55rg.
#
# Connect (I2C is the same as in NUCLEO_WB55.py):
# - TX=PC1 to RX=PC0 (A0 to A1 on Arduino header)
# - PA5 to PB8=I2C1_SCL (D13 to D15 on Arduino header)
# - PA6 to PB9=I2C1_SDA (D12 to D14 on Arduino header)

from machine import Pin

uart_loopback_args = ("lpuart1",)
uart_loopback_kwargs = {}

spi_standalone_args_list = [("spi1",)]

i2c_loopback_controller_kwargs = {"scl": Pin(("gpioa", 5)), "sda": Pin(("gpioa", 6))}
i2c_loopback_target_args = ("i2c1",)  # PB8/PB9, Arduino header D15/D14
i2c_loopback_target_kwargs = {}
