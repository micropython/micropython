This firmware is for the Waveshare ESP32-P4-WIFI6-Touch-LCD-7B
(SKU 32510), with 32 MiB flash, 32 MiB PSRAM and an ESP32-C6 wireless
coprocessor.

The default firmware targets ESP32-P4 **Rev3.x silicon**. Use the **REV1**
variant only for earlier ESP32-P4 Rev1.x silicon, including v1.3. These
firmwares are not interchangeable. Check the chip revision reported by
esptool; never select firmware by the PCB revision or the display model.

For revision v3.2, use ESP-IDF v5.5.5 or a newer version supported by this
MicroPython port. Earlier SDK images may fail during boot despite accepting
the chip revision. See Espressif's compatibility advisory:
https://documentation.espressif.com/AR2026-004_Compatibility_Advisory_for_ESP32-P4_Chip_Revision_v3.2_EN.html

Use the USB TO UART connector to flash the downloaded firmware following
the instructions below. If necessary, hold BOOT while pressing and releasing
RESET, then release BOOT to enter the ROM downloader. The firmware image is
flashed at offset 0x2000. After resetting, the same connector provides a
115200-baud REPL through the UART0 bridge (TX GPIO37, RX GPIO38).

WiFi and BLE use ESP-Hosted on the onboard ESP32-C6. The coprocessor must
already have compatible ESP-Hosted slave firmware; flashing MicroPython to
the ESP32-P4 does not update it. ESP-NOW is not supported.

I2C(0) defaults to SDA GPIO7 and SCL GPIO8. The microSD slot uses SDMMC slot 0
with a four-bit bus and LDO4. I2S is enabled, but audio codec configuration
requires a separate driver.

The stock firmware does not include LCD, touch, LVGL or other onboard
peripheral drivers. These require separate compatible drivers and application
code; flashing this firmware does not start a graphical interface.
