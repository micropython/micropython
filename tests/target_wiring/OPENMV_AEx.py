# Target wiring for OPENMV_AE3 and OPENMV_AE4.
#
# Connect:
# - P4 to P5 on the pin header (P0_5 and P0_4, UART1 TX and RX).

uart_loopback_args = (1,)
uart_loopback_kwargs = {}

spi_standalone_args_list = [(0,)]

pwm_loopback_pins = [("P5", "P4")]

adc_loopback_pins = [("P4", "P5"), ("P5", "P4")]

# CAN args assume no connection for single device tests
can_args = (1,)
can_kwargs = {}
