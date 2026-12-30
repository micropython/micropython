#include "mphalport.h"

#define TFT_LED GPIO_NUM_38

// Disable the TFT backlight since it's active low
static void disable_tft_backlight() {
    mp_hal_pin_output(TFT_LED);
    mp_hal_pin_write(TFT_LED, 1);
}

void LILYGO_T_DONGLE_S3_board_startup(void) {
    disable_tft_backlight();
    boardctrl_startup();
}
