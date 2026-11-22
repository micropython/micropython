# Target wiring for KIT_PSE84_AI.
#
# Connect:
# - P16_0 to P16_1 (header pins 6 and 5)
# - P17_0 to P17_2 (header pins 17 and 19?; 17 has 4.7k external pull-ups)
# - P17_1 to P17_3 (header pins 18 and 20?; 18 has 4.7k external pull-ups)

pin_loopback_pins = [("P16_0", "P16_1")]

# UART(10) is on P16_1/P16_0.
uart_loopback_args = ()
uart_loopback_kwargs = {"tx": "P16_1", "rx": "P16_0"}

i2c_loopback_controller_kwargs = {"scl": "P17_2", "sda": "P17_3"}
i2c_loopback_target_args = (5,)  # on pins P17_0/P17_1
i2c_loopback_target_kwargs = {}
