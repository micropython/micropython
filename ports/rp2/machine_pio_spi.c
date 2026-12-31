/*
 * This file is part of the MicroPython project, http://micropython.org/
 *
 * The MIT License (MIT)
 *
 * Copyright (c) 2026 WIZnet Co., Ltd.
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

// machine.PIOSPI: an SPI controller on any GPIOs, built on a PIO state machine.
//
// With mosi/miso it is an ordinary full-duplex SPI bus.  With data=(io0, ...)
// it drives 2 or 4 consecutive data lines in turn, as dual or quad SPI: a
// transfer either writes on all the lines or reads on all of them.  Either way
// it implements the machine.SPI protocol, so C drivers can use it like any
// other SPI bus.  Only SPI mode 0 and 8-bit, MSB-first transfers are supported.
// Chip select is left to the caller, as with machine.SPI.

#include "py/runtime.h"
#include "py/mperrno.h"
#include "py/mphal.h"
#include "extmod/modmachine.h"
#include "extmod/modnetwork.h"
#include "modmachine.h"

#include "hardware/clocks.h"
#include "hardware/pio.h"

#if MICROPY_PY_MACHINE_PIOSPI

#define PIOSPI_DEFAULT_BAUDRATE (1000000)
#define PIOSPI_MAX_PROGRAM_LEN  (7)
#define PIOSPI_FIFO_DEPTH       (4)

// Full duplex, one data line each way.  4 PIO cycles per bit:
//     out pins, 1   side 0       ; set MOSI with SCK low (stalls here when idle)
//     nop           side 1 [1]   ; the device samples on the rising edge
//     in  pins, 1   side 0       ; sample MISO just before SCK falls
// MISO is read as SCK falls rather than as it rises: the input synchroniser
// delays it by two system clocks, so at high baudrates a sample taken on the
// rising edge can still see the previous bit.  The in autopushes, and if the
// RX FIFO were full it would stall after SCK has fallen and sample the next
// bit, so a transfer keeps less than a FIFO's worth of bytes in flight.
#define PIOSPI_FD_CYCLES_PER_BIT (4)

// Half duplex, N data lines.  Writing is 2 PIO cycles per beat:
//  0: out pins, N   side 0       ; set the lines with SCK low (stalls here when idle)
//  1: nop           side 1       ; the device samples on the rising edge
// Reading is 4 PIO cycles per beat, counting down X:
//  2: nop                 side 1   ; rising edge; the device moves on at the falling one
//  3: in  pins, N         side 0   ; sample just before SCK falls
//  4: push iffull block   side 0   ; hand over each full byte
//  5: jmp x-- 2           side 0
//  6: jmp 6               side 0   ; done, hold SCK low
// The reader cannot pace the device, so the push is its own instruction: if
// the RX FIFO is full the program stalls there, with the beat already sampled,
// rather than in an autopushing in after SCK has fallen.
#define PIOSPI_HD_WRITE_CYCLES_PER_BEAT (2)
#define PIOSPI_HD_READ_CYCLES_PER_BEAT (4)
#define PIOSPI_HD_WRITE (0)
#define PIOSPI_HD_READ (2)
#define PIOSPI_HD_DONE (6)

// The objects live in static memory, like the hardware SPI ones, so that a C
// driver holding on to one across a soft reset finds it released rather than
// freed.  A slot is in use while its program is loaded.
typedef struct _machine_pio_spi_obj_t {
    mp_obj_base_t base;
    PIO pio;
    uint sm;
    uint offset;
    uint16_t instructions[PIOSPI_MAX_PROGRAM_LEN];
    pio_program_t program;
    uint32_t baudrate;
    uint8_t sck;
    uint8_t mosi;  // also io0 in dual/quad mode
    uint8_t miso;
    uint8_t width; // 1 = full duplex, 2 or 4 = half duplex
} machine_pio_spi_obj_t;

static machine_pio_spi_obj_t machine_pio_spi_obj[NUM_PIOS * NUM_PIO_STATE_MACHINES];

static void machine_pio_spi_set_clkdiv(machine_pio_spi_obj_t *self, uint32_t cycles_per_beat) {
    float div = (float)clock_get_hz(clk_sys) / ((float)self->baudrate * cycles_per_beat);
    if (div < 1.0f) {
        div = 1.0f;
    }
    pio_sm_set_clkdiv(self->pio, self->sm, div);
}

static inline bool machine_pio_spi_in_use(machine_pio_spi_obj_t *self) {
    return self->program.length != 0;
}

static void machine_pio_spi_release(machine_pio_spi_obj_t *self) {
    if (machine_pio_spi_in_use(self)) {
        pio_sm_set_enabled(self->pio, self->sm, false);
        pio_remove_program_and_unclaim_sm(&self->program, self->pio, self->sm, self->offset);
        self->program.length = 0;
    }
}

// Called on soft reset.  An active lwIP WIZnet interface outlives the soft
// reset and keeps polling the chip, so the bus it uses is kept as well.
void machine_pio_spi_deinit_all(void) {
    #if MICROPY_PY_LWIP && MICROPY_PY_NETWORK_WIZNET5K
    mp_obj_t nic_spi = wiznet5k_get_active_spi();
    #endif
    for (size_t i = 0; i < MP_ARRAY_SIZE(machine_pio_spi_obj); ++i) {
        #if MICROPY_PY_LWIP && MICROPY_PY_NETWORK_WIZNET5K
        if (nic_spi == MP_OBJ_FROM_PTR(&machine_pio_spi_obj[i])) {
            continue;
        }
        #endif
        machine_pio_spi_release(&machine_pio_spi_obj[i]);
    }
}

static void machine_pio_spi_hw_init(machine_pio_spi_obj_t *self) {
    uint16_t *instr = self->instructions;
    uint len;
    uint pin_lo, pin_hi;

    if (self->width == 1) {
        instr[0] = pio_encode_out(pio_pins, 1) | pio_encode_sideset(1, 0);
        instr[1] = pio_encode_nop() | pio_encode_sideset(1, 1) | pio_encode_delay(1);
        instr[2] = pio_encode_in(pio_pins, 1) | pio_encode_sideset(1, 0);
        len = 3;
        pin_lo = MIN(self->sck, MIN(self->mosi, self->miso));
        pin_hi = MAX(self->sck, MAX(self->mosi, self->miso));
    } else {
        instr[0] = pio_encode_out(pio_pins, self->width) | pio_encode_sideset(1, 0);
        instr[1] = pio_encode_nop() | pio_encode_sideset(1, 1);
        instr[2] = pio_encode_nop() | pio_encode_sideset(1, 1);
        instr[3] = pio_encode_in(pio_pins, self->width) | pio_encode_sideset(1, 0);
        instr[4] = pio_encode_push(true, true) | pio_encode_sideset(1, 0);
        instr[5] = pio_encode_jmp_x_dec(PIOSPI_HD_READ) | pio_encode_sideset(1, 0);
        instr[6] = pio_encode_jmp(PIOSPI_HD_DONE) | pio_encode_sideset(1, 0);
        len = 7;
        pin_lo = MIN(self->sck, self->mosi);
        pin_hi = MAX(self->sck, self->mosi + self->width - 1);
    }
    self->program.instructions = instr;
    self->program.length = len;
    self->program.origin = -1;
    self->program.pio_version = 0;
    #if PICO_PIO_VERSION > 0
    // The 16-pin GPIO ranges the program uses.
    self->program.used_gpio_ranges = 0;
    for (uint p = pin_lo; p <= pin_hi; p += 16) {
        self->program.used_gpio_ranges |= 1 << (p / 16);
    }
    self->program.used_gpio_ranges |= 1 << (pin_hi / 16);
    #endif

    if (!pio_claim_free_sm_and_add_program_for_gpio_range(&self->program, &self->pio, &self->sm, &self->offset, pin_lo, pin_hi - pin_lo + 1, true)) {
        self->program.length = 0;
        mp_raise_OSError(MP_EBUSY);
    }

    PIO pio = self->pio;
    uint sm = self->sm;
    pio_sm_config c = pio_get_default_sm_config();
    sm_config_set_sideset(&c, 1, false, false);
    sm_config_set_sideset_pins(&c, self->sck);
    sm_config_set_out_pins(&c, self->mosi, self->width);
    sm_config_set_in_pins(&c, self->width == 1 ? self->miso : self->mosi);
    // MSB first, a byte at a time in each direction.  Half duplex pushes
    // explicitly, see above.
    sm_config_set_out_shift(&c, false, true, 8);
    sm_config_set_in_shift(&c, false, self->width == 1, 8);
    if (self->width == 1) {
        sm_config_set_wrap(&c, self->offset, self->offset + 2);
    }
    pio_sm_init(pio, sm, self->offset, &c);

    // SCK idles low, and the data lines start as inputs.
    pio_sm_set_pins_with_mask(pio, sm, 0, 1u << self->sck);
    pio_sm_set_consecutive_pindirs(pio, sm, self->sck, 1, true);
    pio_gpio_init(pio, self->sck);
    if (self->width == 1) {
        pio_sm_set_consecutive_pindirs(pio, sm, self->mosi, 1, true);
        pio_sm_set_consecutive_pindirs(pio, sm, self->miso, 1, false);
        pio_gpio_init(pio, self->mosi);
        pio_gpio_init(pio, self->miso);
        machine_pio_spi_set_clkdiv(self, PIOSPI_FD_CYCLES_PER_BIT);
        pio_sm_set_enabled(pio, sm, true);
    } else {
        pio_sm_set_consecutive_pindirs(pio, sm, self->mosi, self->width, false);
        for (uint i = 0; i < self->width; ++i) {
            pio_gpio_init(pio, self->mosi + i);
        }
    }
}

// Run the half-duplex program from entry, with the data lines set up for it.
static void machine_pio_spi_hd_start(machine_pio_spi_obj_t *self, uint entry, uint wrap_target, uint wrap, bool output, uint32_t cycles_per_beat) {
    PIO pio = self->pio;
    uint sm = self->sm;
    uint offset = self->offset;
    pio_sm_set_enabled(pio, sm, false);
    pio_sm_set_wrap(pio, sm, offset + wrap_target, offset + wrap);
    pio_sm_clear_fifos(pio, sm);
    pio_sm_restart(pio, sm);
    machine_pio_spi_set_clkdiv(self, cycles_per_beat);
    pio_sm_clkdiv_restart(pio, sm);
    pio_sm_set_consecutive_pindirs(pio, sm, self->mosi, self->width, output);
    pio_sm_exec(pio, sm, pio_encode_jmp(offset + entry));
}

static void machine_pio_spi_hd_write(machine_pio_spi_obj_t *self, size_t len, const uint8_t *src) {
    PIO pio = self->pio;
    uint sm = self->sm;
    machine_pio_spi_hd_start(self, PIOSPI_HD_WRITE, PIOSPI_HD_WRITE, PIOSPI_HD_WRITE + 1, true, PIOSPI_HD_WRITE_CYCLES_PER_BEAT);
    pio_sm_set_enabled(pio, sm, true);
    io_rw_8 *txfifo = (io_rw_8 *)&pio->txf[sm];
    for (size_t i = 0; i < len; ++i) {
        while (pio_sm_is_tx_fifo_full(pio, sm)) {
        }
        *txfifo = src[i];
    }
    // Wait until the last bits are out, when the program stalls on an empty FIFO.
    uint32_t stall = 1u << (PIO_FDEBUG_TXSTALL_LSB + sm);
    pio->fdebug = stall;
    while (!(pio->fdebug & stall)) {
    }
    pio_sm_set_enabled(pio, sm, false);
}

static void machine_pio_spi_hd_read(machine_pio_spi_obj_t *self, size_t len, uint8_t *dest) {
    PIO pio = self->pio;
    uint sm = self->sm;
    machine_pio_spi_hd_start(self, PIOSPI_HD_READ, PIOSPI_HD_READ, PIOSPI_HD_DONE, false, PIOSPI_HD_READ_CYCLES_PER_BEAT);
    // X counts the beats left; set it through the FIFO before starting.
    pio_sm_put(pio, sm, len * (8 / self->width) - 1);
    pio_sm_exec(pio, sm, pio_encode_pull(false, true));
    pio_sm_exec(pio, sm, pio_encode_mov(pio_x, pio_osr));
    pio_sm_set_enabled(pio, sm, true);
    io_rw_8 *rxfifo = (io_rw_8 *)&pio->rxf[sm];
    for (size_t i = 0; i < len; ++i) {
        while (pio_sm_is_rx_fifo_empty(pio, sm)) {
        }
        dest[i] = *rxfifo;
    }
    pio_sm_set_enabled(pio, sm, false);
}

static void machine_pio_spi_fd_transfer(machine_pio_spi_obj_t *self, size_t len, const uint8_t *src, uint8_t *dest) {
    PIO pio = self->pio;
    uint sm = self->sm;
    io_rw_8 *txfifo = (io_rw_8 *)&pio->txf[sm];
    io_rw_8 *rxfifo = (io_rw_8 *)&pio->rxf[sm];
    size_t tx_remain = len;
    size_t rx_remain = len;
    while (tx_remain || rx_remain) {
        if (tx_remain && rx_remain - tx_remain < PIOSPI_FIFO_DEPTH) {
            *txfifo = src ? src[len - tx_remain] : 0xff;
            --tx_remain;
        }
        if (rx_remain && !pio_sm_is_rx_fifo_empty(pio, sm)) {
            uint8_t b = *rxfifo;
            if (dest) {
                dest[len - rx_remain] = b;
            }
            --rx_remain;
        }
    }
}

static void machine_pio_spi_transfer(mp_obj_base_t *self_in, size_t len, const uint8_t *src, uint8_t *dest) {
    machine_pio_spi_obj_t *self = (machine_pio_spi_obj_t *)self_in;
    if (!machine_pio_spi_in_use(self) || len == 0) {
        return;
    }
    if (self->width == 1) {
        machine_pio_spi_fd_transfer(self, len, src, dest);
    } else if (dest == NULL) {
        machine_pio_spi_hd_write(self, len, src);
    } else {
        // Half duplex: a transfer with somewhere to put data is a read, and
        // whatever src holds is not sent.
        machine_pio_spi_hd_read(self, len, dest);
    }
}

static void machine_pio_spi_print(const mp_print_t *print, mp_obj_t self_in, mp_print_kind_t kind) {
    machine_pio_spi_obj_t *self = MP_OBJ_TO_PTR(self_in);
    if (self->width == 1) {
        mp_printf(print, "PIOSPI(baudrate=%u, sck=%u, mosi=%u, miso=%u)",
            self->baudrate, self->sck, self->mosi, self->miso);
    } else {
        mp_printf(print, "PIOSPI(baudrate=%u, sck=%u, data=%u..%u)",
            self->baudrate, self->sck, self->mosi, self->mosi + self->width - 1);
    }
}

mp_obj_t machine_pio_spi_new(uint32_t baudrate, unsigned int sck, unsigned int mosi, unsigned int miso, unsigned int width) {
    if (width != 1) {
        miso = mosi;
    }
    machine_pio_spi_obj_t *self = NULL;
    for (size_t i = 0; i < MP_ARRAY_SIZE(machine_pio_spi_obj); ++i) {
        machine_pio_spi_obj_t *slot = &machine_pio_spi_obj[i];
        if (!machine_pio_spi_in_use(slot)) {
            if (self == NULL) {
                self = slot;
            }
        } else if (slot->sck == sck && slot->mosi == mosi && slot->miso == miso && slot->width == width) {
            // A bus on the same pins is the same bus, eg one kept across a
            // soft reset, so reuse it rather than take another state machine.
            slot->baudrate = baudrate;
            if (width == 1) {
                machine_pio_spi_set_clkdiv(slot, PIOSPI_FD_CYCLES_PER_BIT);
            }
            return MP_OBJ_FROM_PTR(slot);
        }
    }
    if (self == NULL) {
        mp_raise_OSError(MP_ENOMEM);
    }
    self->base.type = &machine_pio_spi_type;
    self->baudrate = baudrate;
    self->sck = sck;
    self->mosi = mosi;
    self->miso = miso;
    self->width = width;
    machine_pio_spi_hw_init(self);
    return MP_OBJ_FROM_PTR(self);
}

static mp_obj_t machine_pio_spi_make_new(const mp_obj_type_t *type, size_t n_args, size_t n_kw, const mp_obj_t *all_args) {
    enum { ARG_baudrate, ARG_polarity, ARG_phase, ARG_sck, ARG_mosi, ARG_miso, ARG_data };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_baudrate, MP_ARG_INT, {.u_int = PIOSPI_DEFAULT_BAUDRATE} },
        { MP_QSTR_polarity, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = 0} },
        { MP_QSTR_phase,    MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = 0} },
        { MP_QSTR_sck,      MP_ARG_KW_ONLY | MP_ARG_REQUIRED | MP_ARG_OBJ, {.u_rom_obj = MP_ROM_NONE} },
        { MP_QSTR_mosi,     MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_rom_obj = MP_ROM_NONE} },
        { MP_QSTR_miso,     MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_rom_obj = MP_ROM_NONE} },
        { MP_QSTR_data,     MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_rom_obj = MP_ROM_NONE} },
    };
    mp_arg_val_t args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all_kw_array(n_args, n_kw, all_args, MP_ARRAY_SIZE(allowed_args), allowed_args, args);

    if (args[ARG_polarity].u_int != 0 || args[ARG_phase].u_int != 0) {
        mp_raise_ValueError(MP_ERROR_TEXT("only SPI mode 0 is supported"));
    }
    if (args[ARG_baudrate].u_int <= 0) {
        mp_raise_ValueError(MP_ERROR_TEXT("bad baudrate"));
    }

    uint sck = mp_hal_get_pin_obj(args[ARG_sck].u_obj);
    uint mosi, miso, width;
    if (args[ARG_data].u_obj != mp_const_none) {
        if (args[ARG_mosi].u_obj != mp_const_none || args[ARG_miso].u_obj != mp_const_none) {
            mp_raise_ValueError(MP_ERROR_TEXT("use either data or mosi/miso"));
        }
        size_t n;
        mp_obj_t *pins;
        mp_obj_get_array(args[ARG_data].u_obj, &n, &pins);
        if (n != 2 && n != 4) {
            mp_raise_ValueError(MP_ERROR_TEXT("data needs 2 or 4 pins"));
        }
        width = n;
        mosi = mp_hal_get_pin_obj(pins[0]);
        miso = mosi;
        for (size_t i = 1; i < n; ++i) {
            // The PIO drives the lines as one group, so they must be in order.
            if (mp_hal_get_pin_obj(pins[i]) != mosi + i) {
                mp_raise_ValueError(MP_ERROR_TEXT("data pins must be consecutive"));
            }
        }
    } else {
        if (args[ARG_mosi].u_obj == mp_const_none || args[ARG_miso].u_obj == mp_const_none) {
            mp_raise_ValueError(MP_ERROR_TEXT("need mosi and miso, or data"));
        }
        width = 1;
        mosi = mp_hal_get_pin_obj(args[ARG_mosi].u_obj);
        miso = mp_hal_get_pin_obj(args[ARG_miso].u_obj);
    }

    return machine_pio_spi_new(args[ARG_baudrate].u_int, sck, mosi, miso, width);
}

static void machine_pio_spi_init(mp_obj_base_t *self_in, size_t n_args, const mp_obj_t *pos_args, mp_map_t *kw_args) {
    machine_pio_spi_obj_t *self = (machine_pio_spi_obj_t *)self_in;
    enum { ARG_baudrate };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_baudrate, MP_ARG_INT, {.u_int = -1} },
    };
    mp_arg_val_t args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all(n_args, pos_args, kw_args, MP_ARRAY_SIZE(allowed_args), allowed_args, args);
    if (args[ARG_baudrate].u_int > 0) {
        self->baudrate = args[ARG_baudrate].u_int;
        if (machine_pio_spi_in_use(self) && self->width == 1) {
            machine_pio_spi_set_clkdiv(self, PIOSPI_FD_CYCLES_PER_BIT);
        }
    }
}

static void machine_pio_spi_deinit(mp_obj_base_t *self_in) {
    machine_pio_spi_release((machine_pio_spi_obj_t *)self_in);
}

static const mp_machine_spi_p_t machine_pio_spi_p = {
    .init = machine_pio_spi_init,
    .deinit = machine_pio_spi_deinit,
    .transfer = machine_pio_spi_transfer,
};

MP_DEFINE_CONST_OBJ_TYPE(
    machine_pio_spi_type,
    MP_QSTR_PIOSPI,
    MP_TYPE_FLAG_NONE,
    make_new, machine_pio_spi_make_new,
    print, machine_pio_spi_print,
    protocol, &machine_pio_spi_p,
    locals_dict, &mp_machine_spi_locals_dict
    );

#endif // MICROPY_PY_MACHINE_PIOSPI
