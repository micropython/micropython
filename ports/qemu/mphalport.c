/*
 * This file is part of the MicroPython project, http://micropython.org/
 *
 * The MIT License (MIT)
 *
 * Copyright (c) 2024 Damien P. George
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
#include "py/runtime.h"
#include "py/stream.h"
#include "shared/runtime/semihosting.h"
#include "uart.h"

// UART is better behaved with redirection under qemu-system-arm, so prefer that for stdio.
#define USE_UART (1)
#define USE_SEMIHOSTING (0)

uintptr_t ticks_ms(void);
uintptr_t ticks_us(void);

uintptr_t mp_hal_stdio_poll(uintptr_t poll_flags) {
    #if USE_UART
    if ((poll_flags & MP_STREAM_POLL_RD) && uart_rx_any()) {
        return MP_STREAM_POLL_RD;
    }
    #endif
    return 0;
}

int mp_hal_stdin_rx_chr(void) {
    for (;;) {
        #if USE_UART
        int c = uart_rx_chr();
        if (c >= 0) {
            return c;
        }
        #endif
        #if USE_SEMIHOSTING
        char str[1];
        int ret = mp_semihosting_read(mp_semihosting_stdout, str, 1);
        if (ret == 0) {
            return str[0];
        }
        #endif
    }
}

mp_uint_t mp_hal_stdout_tx_strn(const char *str, size_t len) {
    #if USE_UART
    uart_tx_strn(str, len);
    #endif
    #if USE_SEMIHOSTING
    mp_semihosting_write(mp_semihosting_stdout, str, len);
    #endif
    return len;
}

mp_uint_t mp_hal_ticks_ms(void) {
    return ticks_ms();
}

mp_uint_t mp_hal_ticks_us(void) {
    return ticks_us();
}

void mp_hal_delay_ms(mp_uint_t ms) {
    mp_uint_t start = mp_hal_ticks_ms();
    do {
        mp_event_handle_nowait();
    } while (mp_hal_ticks_ms() - start < ms);
}

void mp_hal_delay_us(mp_uint_t us) {
    mp_uint_t start = mp_hal_ticks_us();
    while (mp_hal_ticks_us() - start < us) {
    }
}

mp_uint_t mp_hal_ticks_cpu(void) {
    return 0;
}

// Provide a pseudo-random number generator using a LCG.
static uint32_t random_state;
uint32_t mp_hal_get_pseudo_random_u32(void) {
    random_state = random_state * 1664525 + 1013904223;
    return random_state;
}

void mp_hal_get_random(size_t n, uint8_t *buf) {
    for (size_t i = 0; i < n; ++i) {
        buf[i] = mp_hal_get_pseudo_random_u32() >> 24;
    }
}

// QEMU has no unique hardware ID, so return a fixed LAA.
void mp_hal_get_mac(int idx, uint8_t buf[6]) {
    buf[0] = 0x02;
    buf[1] = 0x00;
    buf[2] = 0x00;
    buf[3] = 0x12;
    buf[4] = 0x34;
    buf[5] = 0x56 + idx;
}
