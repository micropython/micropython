// This file is needed by ospi_xip/source/ospi/ospi_drv.c.
#define OSPI_XIP_ENABLE_AES_DECRYPTION (0)
#define OSPI_XIP_RX_SAMPLE_DELAY (4)
// At 200MHz (baud divider 2) the drive edge must be 0, so the TXD/OE
// lines are delayed instead. Each delay step is ~350ps.
#define OSPI_XIP_DDR_DRIVE_EDGE (0)
#define OSPI_XIP_TXD_DELAY (4)
// At 200MHz the data lines arrive skewed relative to the read strobe (D6
// late, D1/D2/D4 early), and under sustained reads (e.g. from the NPU)
// the window is only 2 RXDS steps wide. Delaying all data lines but D6
// moves it to RXDS 8..9. Delays are per line, D0 first.
#define OSPI_XIP_RXD_DELAY {4, 6, 6, 2, 6, 2, 0, 2}
#define OSPI_XIP_RXDS_DELAY (8)
