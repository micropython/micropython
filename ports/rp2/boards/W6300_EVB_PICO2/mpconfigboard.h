// Board config for Wiznet W6300-EVB-Pico2.

// Board and hardware specific configuration
#define MICROPY_HW_BOARD_NAME               "W6300-EVB-Pico2"

// Enable networking.
#define MICROPY_PY_NETWORK                  (1)
#define MICROPY_PY_NETWORK_HOSTNAME_DEFAULT "W6300-EVB-PICO2"

// Wiznet HW config.  The W6300 is wired for quad SPI, on io0-io3 = GPIO18-21,
// which needs machine.PIOSPI.
#define MICROPY_HW_WIZNET_SPI_BAUDRATE      (20 * 1000 * 1000)
#define MICROPY_HW_WIZNET_SPI_SCK           (17)
#define MICROPY_HW_WIZNET_SPI_IO0           (18)
#define MICROPY_HW_WIZNET_SPI_MAKE_NEW()    machine_pio_spi_new(MICROPY_HW_WIZNET_SPI_BAUDRATE, \
    MICROPY_HW_WIZNET_SPI_SCK, MICROPY_HW_WIZNET_SPI_IO0, 0, 4)
#define MICROPY_HW_WIZNET_PIN_CS            (16)
#define MICROPY_HW_WIZNET_PIN_RST           (22)
// Connecting the INTN pin enables RECV interrupt handling of incoming data.
#define MICROPY_HW_WIZNET_PIN_INTN          (15)
