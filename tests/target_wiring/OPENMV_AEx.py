# Target wiring for OPENMV_AE3 and OPENMV_AE4.
#
# Connect:
# - P4 to P5 on the pin header (P0_5 and P0_4, UART1 TX and RX).

# Target wiring for OPENMV_AE3 board.
#
# Break out board V4 left pins mapping (it's wired incorrectly):
# - p3 = p5_2
# - p2 = p5_3
# - p1 = p5_0
# - p0 = p5_1
# - p4 = p0_5
# - p5 = p0_4
#
# Connect:
# - P4 and P5 (P0_5/P0_4, for UART1 TX and RX)
# - P0 and P2
# - P1 and P3
#
# NOTE: this board now fails pin tests, OPEN_DRAIN and PULL_UP
# they should pass on pure 1.8v pins without the voltage buffers

pin_loopback_pins = [("P4", "P5"), ("P0", "P2"), ("P1", "P3")]

pwm_loopback_pins = pin_loopback_pins

uart_loopback_args = (1,)
uart_loopback_kwargs = {}

spi_standalone_args_list = [(0,)]

adc_loopback_pins = [("P4", "P5"), ("P5", "P4")]

i2c_loopback_controller_kwargs = {"scl": "P2", "sda": "P3"}
i2c_loopback_target_args = (2,)  # on pins P0/P1
i2c_loopback_target_kwargs = {}

# CAN args assume no connection for single device tests
can_args = (1,)
can_kwargs = {}
