/*
 * This file is part of the MicroPython project, http://micropython.org/
 *
 * The MIT License (MIT)
 *
 * Copyright (c) 2024-2025 Damien P. George
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

#include "py/mphal.h"
#include "boardctrl.h"
#include "xspi.h"

// Values for OTP fuses for VDDIO2/3/5, to select low voltage mode (<2.5V).
// See RM0486, Section 5, Table 18.
#define BSEC_HW_CONFIG_ID       (124U)
#define BSEC_HWS_HSLV_VDDIO2    (1U << 16)
#define BSEC_HWS_HSLV_VDDIO3    (1U << 15)
#define BSEC_HWS_HSLV_VDDIO5    (1U << 13)

// Whether to program the HSLV fuses that aren't set yet. A board set up for 1.8V
// signalling can set this to 0, for example to leave a shared kit's OTP as it is:
// a bus then only uses its 1.8V range if its fuse is already set.
#ifndef MICROPY_HW_PROGRAM_HSLV_FUSES
#define MICROPY_HW_PROGRAM_HSLV_FUSES (1)
#endif

// Use fixed I/O compensation codes: automatic compensation can distort output edges, and add
// jitter at the temperatures where its codes change (ES0620 erratum 2.2.20).
#define IO_COMPENSATION_FIXED (SYSCFG_VDDCCCR_CS | 8 << SYSCFG_VDDCCCR_RAPSRC_Pos | 7 << SYSCFG_VDDCCCR_RANSRC_Pos)

static void board_config_vdd(void) {
    // TODO: move some of the below code to a common location for all N6 boards?

    // Enable PWR, BSEC and SYSCFG clocks.
    LL_AHB4_GRP1_EnableClock(LL_AHB4_GRP1_PERIPH_PWR);
    LL_APB4_GRP2_EnableClock(LL_APB4_GRP2_PERIPH_BSEC);
    LL_APB4_GRP2_EnableClock(LL_APB4_GRP2_PERIPH_SYSCFG);
    SYSCFG->VDDCCCR = IO_COMPENSATION_FIXED;

    // Program high speed IO optimization fuses if they aren't already set.
    uint32_t fuse;
    BSEC_HandleTypeDef hbsec = { .Instance = BSEC };
    const uint32_t mask = BSEC_HWS_HSLV_VDDIO3 | BSEC_HWS_HSLV_VDDIO5;
    if (HAL_BSEC_OTP_Read(&hbsec, BSEC_HW_CONFIG_ID, &fuse) != HAL_OK) {
        fuse = 0;
    } else if (MICROPY_HW_PROGRAM_HSLV_FUSES && (fuse & mask) != mask) {
        // Program the fuse, and read back the set value.
        if (HAL_BSEC_OTP_Program(&hbsec, BSEC_HW_CONFIG_ID, fuse | mask, HAL_BSEC_NORMAL_PROG) != HAL_OK) {
            fuse = 0;
        } else if (HAL_BSEC_OTP_Read(&hbsec, BSEC_HW_CONFIG_ID, &fuse) != HAL_OK) {
            fuse = 0;
        }
    }

    // Enable Vdd ADC, needed for the ADC to work.
    LL_PWR_EnableVddADC();

    // Configure VDDIO2, which supplies the 1.8V PSRAM.  Only enable 1.8V mode if the fuse
    // is set (the PSRAM driver programs it).
    LL_PWR_EnableVddIO2();
    if (fuse & BSEC_HWS_HSLV_VDDIO2) {
        LL_PWR_SetVddIO2VoltageRange(LL_PWR_VDDIO_VOLTAGE_RANGE_1V8);
    }
    SYSCFG->VDDIO2CCCR = IO_COMPENSATION_FIXED;

    // Configure VDDIO3.  Only enable 1.8V mode if the fuse is set.
    LL_PWR_EnableVddIO3();
    if (fuse & BSEC_HWS_HSLV_VDDIO3) {
        LL_PWR_SetVddIO3VoltageRange(LL_PWR_VDDIO_VOLTAGE_RANGE_1V8);
    }
    SYSCFG->VDDIO3CCCR = IO_COMPENSATION_FIXED;

    // Configure VDDIO4.
    LL_PWR_EnableVddIO4();
    LL_PWR_SetVddIO4VoltageRange(LL_PWR_VDDIO_VOLTAGE_RANGE_3V3);
    SYSCFG->VDDIO4CCCR = IO_COMPENSATION_FIXED;

    // Configure VDDIO5, which supplies the SD card.  It starts at 3.3V (the SD driver
    // selects 1.8V for UHS-I cards, which needs the fuse).
    LL_PWR_EnableVddIO5();
    LL_PWR_SetVddIO5VoltageRange(LL_PWR_VDDIO_VOLTAGE_RANGE_3V3);
    SYSCFG->VDDIO5CCCR |= SYSCFG_VDDIO5CCCR_EN; // enable IO compensation

    // Enable VDD for ADC and USB.
    LL_PWR_EnableVddADC();
    LL_PWR_EnableVddUSB();
}

void mboot_board_early_init(void) {
    board_config_vdd();
    xspi_init();
}

void board_early_init(void) {
    #if !MICROPY_HW_RUNS_FROM_EXT_FLASH
    // Firmware runs directly from SRAM, so configure VDD and enable XSPI flash.
    board_config_vdd();
    xspi_init();
    #endif
}

void board_leave_standby(void) {
    // TODO: move some of the below code to a common location for all N6 boards?

    // Enable PWR, BSEC and SYSCFG clocks.
    LL_AHB4_GRP1_EnableClock(LL_AHB4_GRP1_PERIPH_PWR);
    LL_APB4_GRP2_EnableClock(LL_APB4_GRP2_PERIPH_BSEC);
    LL_APB4_GRP2_EnableClock(LL_APB4_GRP2_PERIPH_SYSCFG);
    SYSCFG->VDDCCCR = IO_COMPENSATION_FIXED;

    // Configure VDDIO2 (1.8V mode selection is retained).
    LL_PWR_EnableVddIO2();
    SYSCFG->VDDIO2CCCR = IO_COMPENSATION_FIXED;

    // Configure VDDIO3 (1.8V mode selection is retained).
    LL_PWR_EnableVddIO3();
    SYSCFG->VDDIO3CCCR = IO_COMPENSATION_FIXED;

    // Configure VDDIO4.
    LL_PWR_EnableVddIO4();
    LL_PWR_SetVddIO4VoltageRange(LL_PWR_VDDIO_VOLTAGE_RANGE_3V3);
    SYSCFG->VDDIO4CCCR = IO_COMPENSATION_FIXED;

    // Configure VDDIO5, which supplies the SD card.
    LL_PWR_EnableVddIO5();
    LL_PWR_SetVddIO5VoltageRange(LL_PWR_VDDIO_VOLTAGE_RANGE_3V3);
    SYSCFG->VDDIO5CCCR |= SYSCFG_VDDIO5CCCR_EN; // enable IO compensation

    // Enable VDD for ADC and USB.
    LL_PWR_EnableVddADC();
    LL_PWR_EnableVddUSB();
}
