/*
 * This file is part of the MicroPython project, http://micropython.org/
 *
 * The MIT License (MIT)
 *
 * Copyright (c) 2026 Infineon Technologies AG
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

#ifndef MICROPY_INCLUDED_PSOC_EDGE_TCPWM_H
#define MICROPY_INCLUDED_PSOC_EDGE_TCPWM_H

#include <stdbool.h>
#include "py/obj.h"
#include "cy_sysclk.h"
#include "cy_device_headers.h"
#include "clk.h"
#include "sys_int.h"
#include "genhdr/pins_af.h"

// Number of TCPWM0 counters, addressed by an id 0 to TCPWM_NUM_ENTRIES - 1.
#define TCPWM_NUM_ENTRIES (MICROPY_PY_MACHINE_TCPWM0_NUM_COUNTERS)

typedef void (*tcpwm_owner_irq_handler_t)(mp_obj_t owner);

typedef struct _tcpwm_obj_t {
    uint8_t id;                             // 0 to TCPWM_NUM_ENTRIES - 1
    uint16_t cnt;                           // TCPWM0 counter number (0-7, 256-279)
    TCPWM_Type *tcpwm;
    en_clk_dst_t clk;
    uint32_t period_max;                    // given by the counter width of its group
    uint32_t trig_out;                      // trigger mux line into the counter's one-to-one trigger input
    pclk_div_obj_t *pclk_div;
    sys_int_cfg_t irq;
    mp_obj_t owner;
    tcpwm_owner_irq_handler_t owner_handler;
} tcpwm_obj_t;

uint32_t tcpwm_get_max_period(uint8_t id);
// TCPWM0 counter number (0-7, 256-279) of the id.
uint16_t tcpwm_get_counter(uint8_t id);
// Id of a TCPWM0 counter number, or -1 if the counter is not available.
int tcpwm_id_from_counter(uint32_t counter_num);
bool tcpwm_is_free(uint8_t id);

// Claims the counter for owner, whose handler is called on the counter interrupt.
// Raises if the counter is already in use.
tcpwm_obj_t *tcpwm_obj_alloc(uint8_t id, mp_obj_t owner, tcpwm_owner_irq_handler_t handler);
// Disables the interrupt and releases the clock and the counter.
void tcpwm_obj_free(tcpwm_obj_t *obj);

// Assigns a clock divider giving the highest counter clock not above target_hz.
// Does nothing if a divider is already assigned.
void tcpwm_clock_init(tcpwm_obj_t *obj, uint32_t target_hz);
void tcpwm_clock_deinit(tcpwm_obj_t *obj);

void tcpwm_irq_init(tcpwm_obj_t *obj);
void tcpwm_irq_deinit(tcpwm_obj_t *obj);

#endif // MICROPY_INCLUDED_PSOC_EDGE_TCPWM_H
