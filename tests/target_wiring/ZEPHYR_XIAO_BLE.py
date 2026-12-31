# Target wiring for zephyr xiao_ble.
#
# Connect:
# - TX=P1.11 to RX=P1.12 (D6 to D7)

uart_loopback_args = ("uart0",)
uart_loopback_kwargs = {}

spi_standalone_args_list = [("spi2",)]
