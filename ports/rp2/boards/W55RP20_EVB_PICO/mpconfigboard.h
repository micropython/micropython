// Board config for Wiznet W55RP20-EVB-Pico.

// Board and hardware specific configuration
#define MICROPY_HW_BOARD_NAME               "W55RP20-EVB-Pico"

// Enable networking.
#define MICROPY_PY_NETWORK                  (1)
#define MICROPY_PY_NETWORK_HOSTNAME_DEFAULT "W55RP20-EVB"

// Wiznet HW config.  The W5500 inside the package is wired to GPIOs no SPI
// peripheral can use, so drive it through machine.PIOSPI.
#define MICROPY_HW_WIZNET_SPI_BAUDRATE      (20 * 1000 * 1000)
#define MICROPY_HW_WIZNET_SPI_SCK           (21)
#define MICROPY_HW_WIZNET_SPI_MOSI          (23)
#define MICROPY_HW_WIZNET_SPI_MISO          (22)
#define MICROPY_HW_WIZNET_SPI_MAKE_NEW()    machine_pio_spi_new(MICROPY_HW_WIZNET_SPI_BAUDRATE, \
    MICROPY_HW_WIZNET_SPI_SCK, MICROPY_HW_WIZNET_SPI_MOSI, MICROPY_HW_WIZNET_SPI_MISO, 1)
#define MICROPY_HW_WIZNET_PIN_CS            (20)
#define MICROPY_HW_WIZNET_PIN_RST           (25)
// Connecting the INTN pin enables RECV interrupt handling of incoming data.
#define MICROPY_HW_WIZNET_PIN_INTN          (24)
