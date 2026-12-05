list(APPEND SDKCONFIG_DEFAULTS
    boards/sdkconfig.flash_2MiB
    boards/ESP32_GENERIC/sdkconfig.d2wd
)

set(MICROPY_FROZEN_MANIFEST ${MICROPY_BOARD_DIR}/manifest_d2wd.py)

list(APPEND MICROPY_DEF_BOARD
    MICROPY_HW_MCU_NAME="ESP32-D2WD"
    # Disable some options to reduce firmware size.
    MICROPY_OPT_COMPUTED_GOTO=0
    MICROPY_PY_NETWORK_LAN=0
    MICROPY_PY_ESP32_RMTRX=0
)
