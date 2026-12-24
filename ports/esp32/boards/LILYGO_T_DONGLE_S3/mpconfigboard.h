#define MICROPY_HW_BOARD_NAME "LILYGO T-Dongle S3"
#define MICROPY_HW_MCU_NAME "ESP32-S3"
#define MICROPY_PY_NETWORK_HOSTNAME_DEFAULT "mpy-t-dongle-s3"

// USB vendor information from reference repository
#define MICROPY_HW_USB_VID 0x303A
#define MICROPY_HW_USB_PID 0x82C1
#define MICROPY_HW_USB_MANUFACTURER_STRING "LilyGo"
#define MICROPY_HW_USB_PRODUCT_FS_STRING "T-Dongle S3"

// This board wires the SD/MMC card to SDMMC slot 0 with a full 4-bit bus.
#define MICROPY_HW_SDMMC_DEFAULT_SLOT (0)
#define MICROPY_HW_SDMMC_DEFAULT_WIDTH (4)
#define MICROPY_HW_SDMMC_CLK (12)
#define MICROPY_HW_SDMMC_CMD (16)
#define MICROPY_HW_SDMMC_D0 (14)
#define MICROPY_HW_SDMMC_D1 (17)
#define MICROPY_HW_SDMMC_D2 (21)
#define MICROPY_HW_SDMMC_D3 (18)

#define MICROPY_BOARD_STARTUP LILYGO_T_DONGLE_S3_board_startup
void LILYGO_T_DONGLE_S3_board_startup(void);
