# Wiznet W6300-EVB-Pico2

## Network Example

To use network / socket based code, connect ethernet port to network with DHCP running:

```
>>> import network
>>> nic = network.WIZNET5K()
>>> nic.active(True)
>>> nic.ifconfig()
('0.0.0.0', '0.0.0.0', '0.0.0.0', '0.0.0.0')
>>> nic.ifconfig("dhcp")
('192.168.0.10', '255.255.255.0', '192.168.0.1', '192.168.0.1')
>>> nic.isconnected()
True
```
At this point standard network communications libraries should work.

The chip is driven through `machine.PIOSPI`.  `network.WIZNET5K()` sets
that up with the board's pins; to do it by hand:

```
>>> import network
>>> from machine import Pin, PIOSPI
>>> spi = PIOSPI(20_000_000, sck=Pin(17), data=(Pin(18), Pin(19), Pin(20), Pin(21)))
>>> nic = network.WIZNET5K(spi, Pin(16), Pin(22))  # spi, cs, reset
```
