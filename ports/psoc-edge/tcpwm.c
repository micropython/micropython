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

#include "py/runtime.h"
#include "tcpwm.h"
#include "clk.h"

/**
 * The file build-<board>/genhdr/pins_af.h contains the macro
 *
 *  MICROPY_PY_MACHINE_TCPWM0_FOR_ALL_COUNTERS(DO)
 *
 *  which uses the X-macro (as argument) pattern to pass a worker
 *  macro DO(idx, grp, cnt) for the list of all the TCPWM0 counters
 *  of the device, where:
 *  - idx: index of the counter (0 to MICROPY_PY_MACHINE_TCPWM0_NUM_COUNTERS - 1).
 *  - grp: TCPWM0 group of the counter.
 *  - cnt: TCPWM0 counter number.
 *
 * The counters are those TCPWM0 LINE alternate functions defined
 * in the boards/pse8x_af.csv file.
 * See tools/boardgen.py and psoc-edge/boards/make-pins.py
 * for more information.
 */

static void tcpwm_irq_handler(uint8_t id);

#define DEFINE_TCPWM_IRQ_HANDLER(_idx, _grp, _cnt) \
    static void tcpwm_irq_handler_##_idx(void) { \
        tcpwm_irq_handler(_idx); \
    }
MICROPY_PY_MACHINE_TCPWM0_FOR_ALL_COUNTERS(DEFINE_TCPWM_IRQ_HANDLER)
#undef DEFINE_TCPWM_IRQ_HANDLER

// The maximum period of a counter is given by the counter width of its group.
#define TCPWM_GRP_PERIOD_MAX(_grp) ((uint32_t)((1ULL << TCPWM_GRP_NR##_grp##_CNT_GRP_CNT_WIDTH) - 1ULL))

#define MAP_TCPWM_CONFIG(_idx, _grp, _cnt) \
    [_idx] = { \
        .id = _idx, \
        .cnt = _cnt, \
        .tcpwm = TCPWM0, \
        .clk = PCLK_TCPWM0_CLOCK_COUNTER_EN##_cnt, \
        .period_max = TCPWM_GRP_PERIOD_MAX(_grp), \
        .trig_out = PERI_0_TRIG_OUT_MUX_3_TCPWM0_ONE_CNT_TR_IN##_cnt, \
        .pclk_div = NULL, \
        .irq = { \
            .irq_num = tcpwm_0_interrupts_##_cnt##_IRQn, \
            .priority = SYS_INT_IRQ_LOWEST_PRIORITY, \
            .handler = tcpwm_irq_handler_##_idx, \
        }, \
        .owner = MP_OBJ_NULL, \
        .owner_handler = NULL, \
    },

static tcpwm_obj_t tcpwm_obj[TCPWM_NUM_ENTRIES] = {
    MICROPY_PY_MACHINE_TCPWM0_FOR_ALL_COUNTERS(MAP_TCPWM_CONFIG)
};
#undef MAP_TCPWM_CONFIG
#undef TCPWM_GRP_PERIOD_MAX

// Shared reference count for the TCPWM0 slave TCPWM_0_SLAVE_NR.
static uint32_t tcpwm_slave_ref_count = 0;

static void tcpwm_slave_init(en_clk_dst_t clk) {
    pclk_div_slave_init(clk, CY_MMIO_TCPWM0_PERI_NR, CY_MMIO_TCPWM0_GROUP_NR, CY_MMIO_TCPWM0_SLAVE_NR);
    tcpwm_slave_ref_count++;
}

static void tcpwm_slave_deinit(void) {
    if (tcpwm_slave_ref_count == 0) {
        return;
    }
    // Only tear the shared slave down once the last counter in use is released.
    if (--tcpwm_slave_ref_count == 0) {
        pclk_div_slave_deinit(CY_MMIO_TCPWM0_PERI_NR, CY_MMIO_TCPWM0_GROUP_NR, CY_MMIO_TCPWM0_SLAVE_NR);
    }
}

static void tcpwm_irq_handler(uint8_t id) {
    tcpwm_obj_t *obj = &tcpwm_obj[id];
    if (obj->owner != MP_OBJ_NULL && obj->owner_handler != NULL) {
        obj->owner_handler(obj->owner);
    }
}

uint32_t tcpwm_get_max_period(uint8_t id) {
    return tcpwm_obj[id].period_max;
}

uint16_t tcpwm_get_counter(uint8_t id) {
    return tcpwm_obj[id].cnt;
}

#define TCPWM_COUNTER_INDEX_CASE(_idx, _grp, _cnt) case _cnt: \
        return _idx;
int tcpwm_id_from_counter(uint32_t counter_num) {
    // All the device counters (from the PDL) must be collected by make-pins.py.
    MP_STATIC_ASSERT(TCPWM_NUM_ENTRIES == TCPWM_GRP_NR0_GRP_GRP_CNT_NR + TCPWM_GRP_NR1_GRP_GRP_CNT_NR);

    switch (counter_num) {
        MICROPY_PY_MACHINE_TCPWM0_FOR_ALL_COUNTERS(TCPWM_COUNTER_INDEX_CASE)
        default:
            return -1;
    }
}
#undef TCPWM_COUNTER_INDEX_CASE

bool tcpwm_is_free(uint8_t id) {
    return tcpwm_obj[id].owner == MP_OBJ_NULL;
}

tcpwm_obj_t *tcpwm_obj_alloc(uint8_t id, mp_obj_t owner, tcpwm_owner_irq_handler_t handler) {
    tcpwm_obj_t *obj = &tcpwm_obj[id];
    if (obj->owner != MP_OBJ_NULL) {
        mp_raise_msg_varg(&mp_type_ValueError,
            MP_ERROR_TEXT("TCPWM0 counter %u is already in use by another Timer, Counter or PWM instance"), (unsigned)obj->cnt);
    }
    tcpwm_slave_init(obj->clk);
    obj->owner = owner;
    obj->owner_handler = handler;
    return obj;
}

void tcpwm_obj_free(tcpwm_obj_t *obj) {
    if (obj->owner == MP_OBJ_NULL) {
        return;
    }
    tcpwm_irq_deinit(obj);
    tcpwm_clock_deinit(obj);
    obj->owner = MP_OBJ_NULL;
    obj->owner_handler = NULL;
    tcpwm_slave_deinit();
}

void tcpwm_clock_init(tcpwm_obj_t *obj, uint32_t target_hz) {
    if (obj->pclk_div != NULL) {
        return;
    }
    uint32_t clk_freq = pclk_div_get_input_freq(obj->clk);
    if (clk_freq == 0U) {
        mp_raise_ValueError(MP_ERROR_TEXT("failed to get TCPWM input clock"));
    }

    // Fractional divider: f_out = f_in / ((divider + 1) + frac / 32).
    // Pick the smallest divisor that keeps f_out at or below target_hz.
    uint64_t scaled_div = ((uint64_t)clk_freq * 32ULL + target_hz - 1ULL) / target_hz;
    if (scaled_div < 32ULL) {
        scaled_div = 32ULL;
    }
    uint32_t divider = (uint32_t)(scaled_div / 32ULL) - 1U;
    uint8_t divider_frac = (uint8_t)(scaled_div % 32ULL);

    pclk_div_obj_t *div = pclk_div_init(obj->clk, divider, divider_frac);
    if (div == NULL) {
        mp_raise_ValueError(MP_ERROR_TEXT("TCPWM clock dividers exhausted"));
    }
    obj->pclk_div = div;
}

void tcpwm_clock_deinit(tcpwm_obj_t *obj) {
    if (obj->pclk_div == NULL) {
        return;
    }
    pclk_div_obj_t *div = obj->pclk_div;
    obj->pclk_div = NULL;
    pclk_div_deinit(div);
}

void tcpwm_irq_init(tcpwm_obj_t *obj) {
    sys_int_init(&obj->irq);
}

void tcpwm_irq_deinit(tcpwm_obj_t *obj) {
    sys_int_deinit(&obj->irq);
}
