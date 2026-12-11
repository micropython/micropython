# cmake file for Wiznet W55RP20-EVB-Pico.

set(PICO_BOARD wiznet_w5100s_evb_pico)
set(PICO_PLATFORM "rp2040")

set(MICROPY_PY_NETWORK_WIZNET5K W5500)
set(MICROPY_PY_LWIP 1)
set(MICROPY_FROZEN_MANIFEST ${MICROPY_BOARD_DIR}/manifest.py)

# The flash inside the W55RP20 has a 16-byte unique ID whose first 8 bytes are
# shared by many chips.  Read all 16 so the SDK uses the last 8, which differ.
list(APPEND MICROPY_DEF_BOARD
    FLASH_UNIQUE_ID_SIZE_BYTES=16
)

if(NOT DEFINED MICROPY_HW_FLASH_STORAGE_BYTES)
    set(MICROPY_HW_FLASH_STORAGE_BYTES 1441792)  # 1408 * 1024
endif()
