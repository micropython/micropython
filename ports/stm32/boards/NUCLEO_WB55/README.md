# NUCLEO_WB55: Update the Bluetooth firmware

The STM32WB55 runs its Bluetooth stack on a second CPU (CPU2), which has its own
firmware from ST: the updater (FUS) and the wireless stack (WS).  Flashing
MicroPython does not update them.

The update runs on the stm32 port.  If you use the Zephyr port, flash the stm32
firmware first, update, then flash Zephyr again.

1. Read the installed versions.  If FUS is older than 1.2.0, update it first with
   STM32CubeProgrammer, see `Release_Notes.html` below.

       mpremote exec "import stm; print('FUS', stm.rfcore_fw_version(0), 'WS', stm.rfcore_fw_version(1))"

2. Get the ST binaries, including `Release_Notes.html`, from
   [STM32CubeWB](https://github.com/STMicroelectronics/STM32CubeWB), directory
   `Projects/STM32WB_Copro_Wireless_Binaries/STM32WB5x`.  Zephyr requires an exact
   version, for example tag `v1.24.0` for Zephyr v4.5.0.

3. Convert them (run in this directory).  Check that the printed WS version is the
   expected one.

       python3 rfcore_makefirmware.py <STM32WB5x directory> <output directory>

4. Copy the files and start the update.

       mpremote cp <output directory>/fus_110.bin <output directory>/ws_ble_hci.bin rfcore_firmware.py :
       mpremote exec "import rfcore_firmware; rfcore_firmware.install_boot()"
       mpremote exec --no-follow "import rfcore_firmware; rfcore_firmware.check_for_updates()"

   The board resets several times and is back after about 20 seconds.  Do not
   remove power or connect to it during this time.

5. Repeat step 1 to verify the WS version, then clean up:

       mpremote rm :boot.py :rfcore_firmware.py :fus_110.bin :ws_ble_hci.bin

   If you had your own `boot.py`, only remove the `rfcore_firmware` lines from it.

Tested with FUS 1.2.0: WS 1.13.2 to 1.24.0.  FUS stays at 1.2.0.
