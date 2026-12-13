# Test machine.UART.IRQ_TXIDLE firing after a transmission.
# Does not require any external connections.
# requires: target-wiring

try:
    from machine import UART

    UART.IRQ_TXIDLE
except (ImportError, AttributeError):
    print("SKIP")
    raise SystemExit

import time, sys
from target_wiring import uart_loopback_args, uart_loopback_kwargs


def irq(u):
    print("IRQ_TXIDLE:", u.irq().flags() == u.IRQ_TXIDLE)


text = "Hello World" * 20

char_margin = 10  # number of characters to wait before and after the expected IRQ firing

if "psoc-edge" in sys.platform:
    char_margin = 100

# Test that the IRQ is called after the write has completed.
for bits_per_s in (2400, 9600, 115200):
    uart = UART(*uart_loopback_args, baudrate=bits_per_s, **uart_loopback_kwargs)
    uart.irq(irq, uart.IRQ_TXIDLE)

    # The IRQ_TXIDLE shall trigger after the message has been sent. Thus
    # the test marks a time window close to the expected of the sending
    # and the time at which the IRQ should have been fired.
    # It is just a rough estimation of 'char_margin' characters before and
    # '2 x char_margin' characters after the data's end.

    bits_per_char = 10  # 1(startbit) + 8(bits) + 1(stopbit) + 0(parity)
    start_time_us = (len(text) - char_margin) * bits_per_char * 1_000_000 // bits_per_s
    window_ms = (2 * char_margin) * bits_per_char * 1_000 // bits_per_s + 1

    print("write", bits_per_s)
    t_start = time.ticks_us()
    uart.write(text)
    # uart.write() may block until most of the data is sent, so measure the
    # window from the start of the write.
    time.sleep_us(max(0, start_time_us - time.ticks_diff(time.ticks_us(), t_start)))
    print("ready")
    time.sleep_ms(window_ms)
    print("done")
