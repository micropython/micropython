The Waveshare ESP32-P4-WIFI6-DB is a development board with an ESP32-P4NRW32X
(chip revision 3.x or later, 32 MiB PSRAM), 32 MiB flash and an ESP32-C5
coprocessor for dual-band Wi-Fi 6 and Bluetooth LE.

The REPL is available on the USB-C port (CH343P USB-UART on UART0, GPIO37/38).
About 30 MiB of the flash are available for the filesystem.

Wi-Fi and Bluetooth
-------------------

The ESP32-C5 is connected via ESP-Hosted over 4-bit SDIO slot 1: CLK=GPIO18,
CMD=GPIO19, D0..D3=GPIO14..17, reset (CHIP_PU)=GPIO54. Do not use these pins
in applications.

The ESP32-C5 must run ESP-Hosted slave firmware. Flashing MicroPython onto the
ESP32-P4 does not update the ESP32-C5. Wi-Fi and BLE work with the slave
firmware pre-installed by Waveshare (ESP-Hosted 2.12.0). ESP-NOW is not
supported through ESP-Hosted.

microSD card
------------

The microSD card slot uses SDMMC slot 0 (CLK=GPIO43, CMD=GPIO44,
D0..D3=GPIO39..42). The card is powered via `SD_PWR_EN` (GPIO45, active low),
which is low by default. Mount a FAT-formatted card with:

```python
from machine import SDCard
import vfs
vfs.mount(SDCard(), "/sd")
```

Documentation: https://docs.waveshare.com/ESP32-P4-WIFI6-DB
