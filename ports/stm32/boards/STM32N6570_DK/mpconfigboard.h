#define MICROPY_HW_BOARD_NAME                   "STM32N6570-DK"
#define MICROPY_HW_MCU_NAME                     "STM32N657X0"

#define MICROPY_GC_STACK_ENTRY_TYPE             uint32_t
#define MICROPY_ALLOC_GC_STACK_SIZE             (128)
#define MICROPY_GC_SPLIT_HEAP                   (1)
#define MICROPY_FATFS_EXFAT                     (1)

#define MICROPY_HW_ENABLE_INTERNAL_FLASH_STORAGE (0)
#define MICROPY_HW_HAS_SWITCH                   (1)
#define MICROPY_HW_HAS_FLASH                    (1)
#define MICROPY_HW_ENABLE_RNG                   (1)
#define MICROPY_HW_ENABLE_RTC                   (1)
#define MICROPY_HW_ENABLE_DAC                   (0)
#define MICROPY_HW_ENABLE_USB                   (1)
#define MICROPY_HW_ENABLE_SDCARD                (1)
#define MICROPY_PY_PYB_LEGACY                   (0)

#define MICROPY_BOARD_EARLY_INIT                board_early_init
#define MICROPY_BOARD_LEAVE_STANDBY             board_leave_standby()

// HSE is 48MHz, this gives a CPU frequency of 800MHz.
#define MICROPY_HW_CLK_PLLM                     (6)
#define MICROPY_HW_CLK_PLLN                     (100)
#define MICROPY_HW_CLK_PLLP1                    (1)
#define MICROPY_HW_CLK_PLLP2                    (1)
#define MICROPY_HW_CLK_PLLFRAC                  (0)

// Pin that selects the VDDCORE SMPS's overdrive voltage, needed for 800MHz.
#define MICROPY_HW_VDDCORE_OVERDRIVE_PIN        (pin_F4)

// The LSE is a 32kHz crystal.
#define MICROPY_HW_RTC_USE_LSE                  (1)
#define MICROPY_HW_RTC_USE_US                   (1)

// External SPI flash, MX66UW1G45GXDI00.
#define MICROPY_HW_XSPIFLASH_SIZE_BITS_LOG2     (30)

// ROMFS config: partition 0 at the end of the external flash, see romfs.ld.
#define MICROPY_HW_ROMFS_ENABLE_EXTERNAL_XSPI   (1)
#define MICROPY_HW_ROMFS_XSPI_SPIBDEV_OBJ       (&spi_bdev)
#define MICROPY_HW_ROMFS_ENABLE_PART0           (1)

// SPI flash, block device config.
#define MICROPY_HW_BDEV_SPIFLASH                (&spi_bdev)
#define MICROPY_HW_BDEV_SPIFLASH_EXTENDED       (&spi_bdev)
#define MICROPY_HW_BDEV_SPIFLASH_CONFIG         (&spiflash_config)
#define MICROPY_HW_BDEV_SPIFLASH_OFFSET_BYTES   (4 * 1024 * 1024)
#define MICROPY_HW_BDEV_SPIFLASH_SIZE_BYTES     (100 * 1024 * 1024)

// UART buses
#define MICROPY_HW_UART1_TX                     (pyb_pin_UART1_TX)
#define MICROPY_HW_UART1_RX                     (pyb_pin_UART1_RX)
#define MICROPY_HW_UART2_TX                     (pyb_pin_UART2_TX) // Arduino D1
#define MICROPY_HW_UART2_RX                     (pyb_pin_UART2_RX) // Arduino D0
#define MICROPY_HW_UART_REPL                    (PYB_UART_1)
#define MICROPY_HW_UART_REPL_BAUD               (115200)

// I2C buses
#define MICROPY_HW_I2C1_SCL                     (pyb_pin_I2C1_SCL) // Arduino D15
#define MICROPY_HW_I2C1_SDA                     (pyb_pin_I2C1_SDA) // Arduino D14
#define MICROPY_HW_I2C2_SCL                     (pyb_pin_I2C2_SCL)
#define MICROPY_HW_I2C2_SDA                     (pyb_pin_I2C2_SDA)

// SPI buses
#define MICROPY_HW_SPI5_NSS                     (pyb_pin_SPI5_CS)   // Arduino D10
#define MICROPY_HW_SPI5_SCK                     (pyb_pin_SPI5_SCK)  // Arduino D13
#define MICROPY_HW_SPI5_MISO                    (pyb_pin_SPI5_MISO) // Arduino D12
#define MICROPY_HW_SPI5_MOSI                    (pyb_pin_SPI5_MOSI) // Arduino D11

// Pressing the USER1 button makes the input go high.
#define MICROPY_HW_USRSW_PIN                    (pyb_pin_BUTTON)
#define MICROPY_HW_USRSW_PULL                   (GPIO_PULLDOWN)
#define MICROPY_HW_USRSW_EXTI_MODE              (GPIO_MODE_IT_RISING)
#define MICROPY_HW_USRSW_PRESSED                (1)

// LEDs: the red LED2 is active low and the green LED1 is active high.
#define MICROPY_HW_LED1                         (pyb_pin_LED_RED)
#define MICROPY_HW_LED2                         (pyb_pin_LED_GREEN)
#define MICROPY_HW_LED_ON(pin)                  ((pin) == pyb_pin_LED_GREEN ? mp_hal_pin_high(pin) : mp_hal_pin_low(pin))
#define MICROPY_HW_LED_OFF(pin)                 ((pin) == pyb_pin_LED_GREEN ? mp_hal_pin_low(pin) : mp_hal_pin_high(pin))

// SD card on SDMMC2, with its pins in the VDDIO5 domain, which SD_SEL switches to 1.8V.
#define MICROPY_HW_SDCARD_SDMMC                 (2)
#define MICROPY_HW_SDCARD_VSELECT_PIN           (pyb_pin_SD_SEL)
#define MICROPY_HW_SDCARD_RESET_PIN             (pyb_pin_PWR_SD_EN)
#define MICROPY_HW_SDCARD_UHS_SWITCH_PATTERN    (SDMMC_SDR104_SWITCH_PATTERN)
#define MICROPY_HW_SDCARD_UHS_CLK_DIV           (0)
#define MICROPY_HW_SDCARD_CK                    (pyb_pin_SD_SDIO_CK)
#define MICROPY_HW_SDCARD_CMD                   (pyb_pin_SD_SDIO_CMD)
#define MICROPY_HW_SDCARD_D0                    (pyb_pin_SD_SDIO_D0)
#define MICROPY_HW_SDCARD_D1                    (pyb_pin_SD_SDIO_D1)
#define MICROPY_HW_SDCARD_D2                    (pyb_pin_SD_SDIO_D2)
#define MICROPY_HW_SDCARD_D3                    (pyb_pin_SD_SDIO_D3)
#define MICROPY_HW_SDCARD_DETECT_PIN            (pyb_pin_SD_DETECT)
#define MICROPY_HW_SDCARD_DETECT_PULL           (GPIO_NOPULL)
#define MICROPY_HW_SDCARD_DETECT_PRESENT        (GPIO_PIN_RESET)

// USB config
#define MICROPY_HW_USB_HS                       (1)
#define MICROPY_HW_USB_HS_IN_FS                 (1)
#define MICROPY_HW_USB_MAIN_DEV                 (USB_PHY_HS_ID)

// Ethernet via RGMII, to a RTL8211F PHY.
#define NETWORK_LAN_PHY                         (ETH_PHY_RTL8211)
#define MICROPY_HW_ETH_MDC                      (pin_D1)
#define MICROPY_HW_ETH_MDIO                     (pin_D12)
#define MICROPY_HW_ETH_RGMII_CLK125             (pin_F2)
#define MICROPY_HW_ETH_RGMII_GTX_CLK            (pin_F0)
#define MICROPY_HW_ETH_RGMII_TXD0               (pin_F12)
#define MICROPY_HW_ETH_RGMII_TXD1               (pin_F13)
#define MICROPY_HW_ETH_RGMII_TXD2               (pin_G3)
#define MICROPY_HW_ETH_RGMII_TXD3               (pin_G4)
#define MICROPY_HW_ETH_RGMII_TX_CTL             (pin_F11)
#define MICROPY_HW_ETH_RGMII_RX_CLK             (pin_F7)
#define MICROPY_HW_ETH_RGMII_RXD0               (pin_F14)
#define MICROPY_HW_ETH_RGMII_RXD1               (pin_F15)
#define MICROPY_HW_ETH_RGMII_RXD2               (pin_F8)
#define MICROPY_HW_ETH_RGMII_RXD3               (pin_F9)
#define MICROPY_HW_ETH_RGMII_RX_CTL             (pin_F10)

/******************************************************************************/
// Bootloader configuration

#define MBOOT_BOARD_EARLY_INIT(initial_r0)      mboot_board_early_init()

#define MBOOT_SPIFLASH_CS                       (pyb_pin_XSPIM_P2_CS)
#define MBOOT_SPIFLASH_SCK                      (pyb_pin_XSPIM_P2_SCK)
#define MBOOT_SPIFLASH_MOSI                     (pyb_pin_XSPIM_P2_IO0)
#define MBOOT_SPIFLASH_MISO                     (pyb_pin_XSPIM_P2_IO1)
#define MBOOT_SPIFLASH_ADDR                     (0x70000000)
#define MBOOT_SPIFLASH_BYTE_SIZE                (128 * 1024 * 1024)
#define MBOOT_SPIFLASH_LAYOUT                   "/0x70000000/32768*4Kg"
#define MBOOT_SPIFLASH_ERASE_BLOCKS_PER_PAGE    (1)
#define MBOOT_SPIFLASH_SPIFLASH                 (&spi_bdev.spiflash)
#define MBOOT_SPIFLASH_CONFIG                   (&spiflash_config)

/******************************************************************************/
// Function and variable declarations

extern const struct _mp_spiflash_config_t spiflash_config;
extern struct _spi_bdev_t spi_bdev;

void mboot_board_early_init(void);
void mboot_board_entry_init(void);

void board_early_init(void);
void board_leave_standby(void);
