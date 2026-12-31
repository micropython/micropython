/*
 * This file is part of the MicroPython project, http://micropython.org/
 *
 * The MIT License (MIT)
 *
 * Copyright 2021 NXP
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

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/drivers/spi.h>

#include "py/runtime.h"
#include "py/gc.h"
#include "py/mphal.h"
#include "py/mperrno.h"
#include "extmod/modmachine.h"
#include "zephyr_device.h"

#if MICROPY_PY_MACHINE_SPI

#define DEFAULT_SPI_BAUDRATE    (50000)
#define DEFAULT_SPI_POLARITY    (0)
#define DEFAULT_SPI_PHASE       (0)
#define DEFAULT_SPI_BITS        (8)
#define DEFAULT_SPI_FIRSTBIT    (SPI_TRANSFER_MSB)
#define SPI_LOOP                (0)    // For testing, enable loop mode by setting SPI_LOOP (1)

typedef struct _machine_hard_spi_obj_t {
    mp_obj_base_t base;
    const struct device *dev;
    struct spi_config config;
} machine_hard_spi_obj_t;

#if CONFIG_SPI_STM32

#include <zephyr/drivers/clock_control/stm32_clock_control.h>
#include <zephyr/drivers/pinctrl.h>

typedef struct _machine_spi_stm32_clock_t {
    const struct device *dev;
    struct stm32_pclken pclken;
} machine_spi_stm32_clock_t;

// If there is more than one clock then the last one is the SPI kernel clock.
#define SPI_STM32_CLOCK_ENTRY(node) \
    { DEVICE_DT_GET(node), STM32_CLOCK_INFO(UTIL_DEC(DT_NUM_CLOCKS(node)), node) },

static const machine_spi_stm32_clock_t machine_spi_stm32_clock[] = {
    DT_FOREACH_STATUS_OKAY(st_stm32_spi, SPI_STM32_CLOCK_ENTRY)
};

#endif

// Return the baudrate which the hardware uses for the requested baudrate.
static uint32_t machine_hard_spi_actual_baudrate(const struct device *dev, uint32_t baudrate) {
    #if CONFIG_SPI_STM32
    // The clock divider is a power of 2, up to 256.  The driver selects the highest baudrate
    // not above the requested one, but fails if the requested one is below the minimum.
    for (size_t i = 0; i < MP_ARRAY_SIZE(machine_spi_stm32_clock); ++i) {
        const machine_spi_stm32_clock_t *clock = &machine_spi_stm32_clock[i];
        uint32_t rate;
        if (clock->dev == dev
            && clock_control_get_rate(DEVICE_DT_GET(STM32_CLOCK_CONTROL_NODE),
                (clock_control_subsys_t)&clock->pclken, &rate) == 0) {
            unsigned int shift = 1;
            while (shift < 8 && (rate >> shift) > baudrate) {
                ++shift;
            }
            return rate >> shift;
        }
    }
    #elif CONFIG_SPI_NRFX_SPI || CONFIG_SPI_NRFX_SPIM
    // The driver selects the highest baudrate not above the requested one,
    // but fails if the requested one is below the minimum of 125 kHz.
    uint32_t rate = 8000000;
    while (rate > 125000 && rate > baudrate) {
        rate >>= 1;
    }
    return rate;
    #endif
    return baudrate;
}

#if CONFIG_MICROPY_SPI_STM32_PINCTRL

typedef struct _machine_spi_stm32_pinctrl_t {
    const struct device *dev;
    const struct pinctrl_dev_config *pcfg;
} machine_spi_stm32_pinctrl_t;

// Some SPI peripherals are only connected internally (eg SUBGHZSPI) and have no pins.
#define SPI_STM32_PINCTRL_DECLARE(node) \
    IF_ENABLED(DT_PINCTRL_HAS_IDX(node, 0), (PINCTRL_DT_DEV_CONFIG_DECLARE(node); ))
#define SPI_STM32_PINCTRL_ENTRY(node) \
    IF_ENABLED(DT_PINCTRL_HAS_IDX(node, 0), ({ DEVICE_DT_GET(node), PINCTRL_DT_DEV_CONFIG_GET(node) }, ))

DT_FOREACH_STATUS_OKAY(st_stm32_spi, SPI_STM32_PINCTRL_DECLARE)

static const machine_spi_stm32_pinctrl_t machine_spi_stm32_pinctrl[] = {
    DT_FOREACH_STATUS_OKAY(st_stm32_spi, SPI_STM32_PINCTRL_ENTRY)
};

#endif

// The driver configures the pins only once, when the device is initialised.  Configure them
// again, because they may have been used as GPIO in the meantime.  Without SCK the STM32 SPI
// peripheral does not receive anything, and a transfer never finishes.
static void machine_hard_spi_configure_pins(const struct device *dev) {
    #if CONFIG_MICROPY_SPI_STM32_PINCTRL
    for (size_t i = 0; i < MP_ARRAY_SIZE(machine_spi_stm32_pinctrl); ++i) {
        const machine_spi_stm32_pinctrl_t *pinctrl = &machine_spi_stm32_pinctrl[i];
        if (pinctrl->dev == dev) {
            int ret = pinctrl_apply_state(pinctrl->pcfg, PINCTRL_STATE_DEFAULT);
            if (ret < 0) {
                mp_raise_OSError(-ret);
            }
            return;
        }
    }
    #endif
}

static void machine_hard_spi_print(const mp_print_t *print, mp_obj_t self_in, mp_print_kind_t kind) {
    machine_hard_spi_obj_t *self = self_in;
    const char *name = zephyr_device_get_name(self->dev);
    mp_printf(print, "SPI(%s, baudrate=%u, polarity=%u, phase=%u, bits=%u, firstbit=%s)",
        name,
        self->config.frequency,
        (self->config.operation & 0x2) >> 1,
        (self->config.operation & 0x4) >> 2,
        (self->config.operation & ~0x1F) >> 5,
        ((self->config.operation & 0x10) >> 4) == SPI_TRANSFER_MSB ? "MSB" : "LSB");
}

mp_obj_t machine_hard_spi_make_new(const mp_obj_type_t *type, size_t n_args, size_t n_kw, const mp_obj_t *all_args) {
    int ret;
    enum { ARG_id, ARG_baudrate, ARG_polarity, ARG_phase, ARG_bits, ARG_firstbit,
           #ifdef CONFIG_MICROPY_DYNAMIC_PINCTRL
           ARG_sck, ARG_mosi, ARG_miso, ARG_cs,
           #endif
    };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_id, MP_ARG_REQUIRED | MP_ARG_OBJ },
        { MP_QSTR_baudrate, MP_ARG_INT, {.u_int = DEFAULT_SPI_BAUDRATE} },
        { MP_QSTR_polarity, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = DEFAULT_SPI_POLARITY} },
        { MP_QSTR_phase, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = DEFAULT_SPI_PHASE} },
        { MP_QSTR_bits, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = DEFAULT_SPI_BITS} },
        { MP_QSTR_firstbit, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = DEFAULT_SPI_FIRSTBIT} },
        #ifdef CONFIG_MICROPY_DYNAMIC_PINCTRL
        { MP_QSTR_sck, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_mosi, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_miso, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_cs, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        #endif
    };

    mp_arg_val_t args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all_kw_array(n_args, n_kw, all_args, MP_ARRAY_SIZE(allowed_args), allowed_args, args);

    const struct device *dev = zephyr_device_find(args[ARG_id].u_obj);

    machine_hard_spi_configure_pins(dev);

    #ifdef CONFIG_MICROPY_DYNAMIC_PINCTRL
    if (args[ARG_sck].u_obj != mp_const_none
        || args[ARG_miso].u_obj != mp_const_none
        || args[ARG_mosi].u_obj != mp_const_none
        || args[ARG_cs].u_obj != mp_const_none) {
        const mp_zephyr_device_data_t *data = zephyr_device_find_data_dev(dev);
        zephyr_device_apply_pinctrl(data, 4, args[ARG_sck].u_obj, args[ARG_miso].u_obj, args[ARG_mosi].u_obj, args[ARG_cs].u_obj);
    }
    #endif

    // deferred-init
    if (!device_is_ready(dev)) {
        ret = device_init(dev);
        if (ret < 0) {
            mp_raise_msg_varg(&mp_type_RuntimeError, MP_ERROR_TEXT("couldn't initialize SPI: %d"), ret);
        }
    }

    struct spi_config cfg = {
        .frequency = machine_hard_spi_actual_baudrate(dev, args[ARG_baudrate].u_int),
        .operation = (SPI_OP_MODE_CONTROLLER |
            args[ARG_polarity].u_int << 1 |
                args[ARG_phase].u_int << 2 |
                SPI_LOOP << 3 |
                args[ARG_firstbit].u_int << 4 |
                args[ARG_bits].u_int << 5 |
                SPI_LINES_SINGLE),
        .slave = 0,
        .cs = {},
    };

    machine_hard_spi_obj_t *self = mp_obj_malloc(machine_hard_spi_obj_t, &machine_spi_type);
    self->dev = dev;
    self->config = cfg;

    return MP_OBJ_FROM_PTR(self);
}

static void machine_hard_spi_init(mp_obj_base_t *obj, size_t n_args, const mp_obj_t *pos_args, mp_map_t *kw_args) {
    enum {ARG_baudrate, ARG_polarity, ARG_phase, ARG_bits, ARG_firstbit};

    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_baudrate, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = -1} },
        { MP_QSTR_polarity, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = -1} },
        { MP_QSTR_phase, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = -1} },
        { MP_QSTR_bits, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = -1} },
        { MP_QSTR_firstbit, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = -1} },
    };

    mp_arg_val_t args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all(n_args, pos_args, kw_args, MP_ARRAY_SIZE(allowed_args), allowed_args, args);

    machine_hard_spi_obj_t *self = (machine_hard_spi_obj_t *)obj;

    machine_hard_spi_configure_pins(self->dev);

    uint32_t baudrate;
    uint16_t operation = self->config.operation;

    if (args[ARG_baudrate].u_int != -1) {
        baudrate = machine_hard_spi_actual_baudrate(self->dev, args[ARG_baudrate].u_int);
    } else {
        baudrate = self->config.frequency;
    }

    if (args[ARG_polarity].u_int != -1) {
        operation = (operation & ~0x2) | (args[ARG_polarity].u_int << 1);
    }

    if (args[ARG_phase].u_int != -1) {
        operation = (operation & ~0x4) | (args[ARG_phase].u_int << 2);
    }

    if (args[ARG_bits].u_int != -1) {
        operation = (operation & 0x1F) | (args[ARG_bits].u_int << 5);
    }

    if (args[ARG_firstbit].u_int != -1) {
        operation = (operation & ~0x10) | (args[ARG_firstbit].u_int << 4);
    }

    struct spi_config cfg = {
        .frequency = baudrate,
        .operation = operation,
        .slave = 0,
        .cs = {},
    };

    self->config = cfg;
}

static void machine_hard_spi_transfer(mp_obj_base_t *obj, size_t len, const uint8_t *src, uint8_t *dest) {
    machine_hard_spi_obj_t *self = (machine_hard_spi_obj_t *)obj;

    int ret;

    struct spi_buf tx_bufs[1];
    tx_bufs[0].buf = (uint8_t *)src;
    tx_bufs[0].len = len;
    const struct spi_buf_set tx = {
        .buffers = tx_bufs,
        .count = ARRAY_SIZE(tx_bufs)
    };

    struct spi_buf rx_bufs[1];
    rx_bufs[0].buf = dest;
    rx_bufs[0].len = len;
    const struct spi_buf_set rx = {
        .buffers = rx_bufs,
        .count = ARRAY_SIZE(rx_bufs)
    };

    ret = spi_transceive(self->dev, &self->config, &tx, &rx);

    if (ret < 0) {
        mp_raise_OSError(-ret);
    }
}

static const mp_machine_spi_p_t machine_hard_spi_p = {
    .init = machine_hard_spi_init,
    .transfer = machine_hard_spi_transfer,
};

MP_DEFINE_CONST_OBJ_TYPE(
    machine_spi_type,
    MP_QSTR_SPI,
    MP_TYPE_FLAG_NONE,
    make_new, machine_hard_spi_make_new,
    print, machine_hard_spi_print,
    protocol, &machine_hard_spi_p,
    locals_dict, &mp_machine_spi_locals_dict
    );

#endif // MICROPY_PY_MACHINE_SPI
