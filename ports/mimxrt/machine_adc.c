/*
 * This file is part of the MicroPython project, http://micropython.org/
 *
 * The MIT License (MIT)
 *
 * Copyright (c) 2021 Philipp Ebensberger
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

// This file is never compiled standalone, it's included directly from
// extmod/machine_adc.c via MICROPY_PY_MACHINE_ADC_INCLUDEFILE.

#include "py/mphal.h"

#if defined(MIMXRT117x_SERIES)
#include "fsl_lpadc.h"
#else
#include "fsl_adc.h"
#endif

#include "fsl_gpio.h"
#include "fsl_iomuxc.h"
#include CLOCK_CONFIG_H

// The ADC class doesn't have any constants for this port.
#define MICROPY_PY_MACHINE_ADC_CLASS_CONSTANTS

#if defined(MIMXRT117x_SERIES)
#define ADC_UV_FULL_RANGE (3840000)
#else
#define ADC_UV_FULL_RANGE (3300000)
#endif

typedef struct _machine_adc_obj_t {
    mp_obj_base_t base;
    ADC_Type *adc;
    uint8_t channel;
    uint8_t channel_group;
    uint8_t bits;
    uint8_t avg_mode;
    uint32_t sample_ns;
    uint32_t adc_cfg_reg;

} machine_adc_obj_t;

static ADC_Type *const adc_bases[] = ADC_BASE_PTRS;

// Calculate the floor value of log2(n)
static mp_int_t log2i(mp_int_t num) {
    mp_int_t res = 0;
    for (; num > 1; num >>= 1) {
        res += 1;
    }
    return res;
}

static void mp_machine_adc_print(const mp_print_t *print, mp_obj_t self_in, mp_print_kind_t kind) {
    (void)kind;
    machine_adc_obj_t *self = MP_OBJ_TO_PTR(self_in);

    // Get ADC adc id
    for (int i = 1; i < sizeof(adc_bases) / sizeof(ADC_Type *); ++i) {
        if (adc_bases[i] == self->adc) {
            mp_printf(
                print,
                "ADC(%u, channel=%u"
                #if defined(MIMXRT117x_SERIES)
                ", channel_input=%u"
                #endif
                ", sample_ns=%u, bits=%u, average=%u)",
                i,
                self->channel
                #if defined(MIMXRT117x_SERIES)
                , self->channel_group
                #endif
                , self->sample_ns, self->bits,
                #if defined(MIMXRT117x_SERIES)
                1 << self->avg_mode
                #else
                self->avg_mode == kADC_HardwareAverageDiasable ? 1 : 1 << (self->avg_mode + 2)
                #endif
                );
            break;
        }
    }
}

static mp_obj_t mp_machine_adc_make_new(const mp_obj_type_t *type, size_t n_args, size_t n_kw, const mp_obj_t *all_args) {
    enum { ARG_pin, ARG_sample_ns, ARG_bits, ARG_average};
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_pin,       MP_ARG_REQUIRED | MP_ARG_OBJ },
        { MP_QSTR_sample_ns, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = 600} },
        { MP_QSTR_bits,      MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = 12} },
        { MP_QSTR_average,   MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = 1} },
    };

    // Parse the arguments.
    mp_arg_val_t args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all_kw_array(n_args, n_kw, all_args, MP_ARRAY_SIZE(allowed_args), allowed_args, args);

    // Unpack and check parameter
    const machine_pin_obj_t *pin = pin_find(args[ARG_pin].u_obj);

    if (pin->adc_list_len == 0) {
        mp_raise_msg_varg(&mp_type_ValueError, MP_ERROR_TEXT("Pin(%q) does not have ADC capabilities"), pin->name);
    }

    // Extract arguments
    ADC_Type *adc_instance = pin->adc_list[0].instance;  // NOTE: we only use the first ADC assignment - multiple assignments are not supported for now
    uint8_t channel = pin->adc_list[0].channel;
    uint8_t channel_group = pin->adc_list[0].channel_group;

    // Create ADC Instance
    machine_adc_obj_t *self = mp_obj_malloc(machine_adc_obj_t, &machine_adc_type);
    self->adc = adc_instance;
    self->channel = (uint8_t)channel;
    self->channel_group = channel_group;

    // get sample_ns
    self->sample_ns = args[ARG_sample_ns].u_int;

    #if defined(MIMXRT117x_SERIES)
    // Configure sample_ns
    // Assume about 20 MHz ADC clock
    #define NS_PER_CLOCK  (50)
    #define NS_SAMPLE_OFFSET ((NS_PER_CLOCK * 7) / 2)

    uint32_t adc_cfg_reg = 0;
    if (self->sample_ns > NS_SAMPLE_OFFSET) {
        uint32_t num = (self->sample_ns - NS_SAMPLE_OFFSET) / NS_PER_CLOCK;
        for (; num > 1 && adc_cfg_reg < 7; num >>= 1) {
            adc_cfg_reg += 1;
        }
        self->sample_ns = (1 << adc_cfg_reg) * NS_PER_CLOCK + NS_SAMPLE_OFFSET;
    } else {
        self->sample_ns = NS_SAMPLE_OFFSET;
    }
    self->adc_cfg_reg = adc_cfg_reg;
    #else
    // Configure sample_ns
    uint32_t ns_per_clock = (uint32_t)(1.0E9 / (CLOCK_GetFreq(kCLOCK_IpgClk) / 16.0));
    uint32_t adc_clk_cycles = self->sample_ns / ns_per_clock;
    if (adc_clk_cycles < 2) {
        adc_clk_cycles = 2;
    }
    if (adc_clk_cycles > 24) {
        adc_clk_cycles = 24;
    }
    if (adc_clk_cycles < 12) {
        uint32_t n = (adc_clk_cycles / 2 - 1);
        if (n > 3) {
            n = 3;
        }
        self->adc_cfg_reg = n << ADC_CFG_ADSTS_SHIFT;
        self->sample_ns = (n + 1) * 2 * ns_per_clock;
    } else {
        uint32_t n = (adc_clk_cycles - 8) / 4 - 1;
        self->adc_cfg_reg = (n << ADC_CFG_ADSTS_SHIFT) | ADC_CFG_ADLSMP_MASK;
        self->sample_ns = (n + 3) * 4 * ns_per_clock;
    }
    #endif
    // get bits
    self->bits = args[ARG_bits].u_int;
    #if defined(MIMXRT117x_SERIES)
    if (self->bits != 12) {
        mp_raise_ValueError(MP_ERROR_TEXT("invalid bits"));
    }
    #else
    if (self->bits != 12 && self->bits != 10 && self->bits != 8) {
        mp_raise_ValueError(MP_ERROR_TEXT("invalid bits"));
    }
    self->adc_cfg_reg |= ADC_CFG_MODE((self->bits - 8) / 2); // map 8, 10, 12 to 0, 1, 2
    #endif

    // Get average
    mp_int_t average = args[ARG_average].u_int;
    #if defined(MIMXRT117x_SERIES)
    self->avg_mode = MIN(log2i(average), kLPADC_HardwareAverageCount128);
    #else
    if (average < 4) {
        self->avg_mode = kADC_HardwareAverageDiasable;
    } else {
        self->avg_mode = MIN(log2i(average) - 2, kADC_HardwareAverageCount32);
    }
    #endif

    return MP_OBJ_FROM_PTR(self);
}

// read_u16()
#if defined(MIMXRT117x_SERIES)
static mp_int_t mp_machine_adc_read_u16(machine_adc_obj_t *self) {
    lpadc_conv_command_config_t adc_config;
    lpadc_conv_trigger_config_t trigger_config;

    // Set ADC configuration
    LPADC_GetDefaultConvCommandConfig(&adc_config);
    adc_config.channelNumber = self->channel;
    adc_config.sampleScaleMode = kLPADC_SamplePartScale;
    adc_config.sampleTimeMode = self->adc_cfg_reg;
    adc_config.hardwareAverageMode = self->avg_mode;
    if (self->channel_group == 0) {
        adc_config.sampleChannelMode = kLPADC_SampleChannelSingleEndSideA;
    } else {
        adc_config.sampleChannelMode = kLPADC_SampleChannelSingleEndSideB;
    }
    LPADC_SetConvCommandConfig(self->adc, 1, &adc_config);

    // Set Trigger mode
    LPADC_GetDefaultConvTriggerConfig(&trigger_config);
    trigger_config.targetCommandId = 1;
    LPADC_SetConvTriggerConfig(self->adc, 0U, &trigger_config);

    // Measure input voltage
    LPADC_DoSoftwareTrigger(self->adc, 1U);
    lpadc_conv_result_t result_struct;
    while (!LPADC_GetConvResult(self->adc, &result_struct)) {
    }

    return result_struct.convValue * 2;
}

void machine_adc_init(void) {
    lpadc_config_t adc_config;        // Set ADC configuration
    LPADC_GetDefaultConfig(&adc_config);
    adc_config.enableAnalogPreliminary = true;
    adc_config.referenceVoltageSource = kLPADC_ReferenceVoltageAlt1;
    LPADC_Init(LPADC1, &adc_config);
    LPADC_Init(LPADC2, &adc_config);
}

#else

static mp_int_t mp_machine_adc_read_u16(machine_adc_obj_t *self) {
    // Set the sample time
    self->adc->CFG = (self->adc->CFG & ~(ADC_CFG_ADLSMP_MASK | ADC_CFG_ADSTS_MASK | ADC_CFG_MODE_MASK)) |
        self->adc_cfg_reg;
    // Set the average mode
    ADC_SetHardwareAverageConfig(self->adc, self->avg_mode);
    // Initiate conversion
    adc_channel_config_t channel_config = {
        .channelNumber = self->channel,
        .enableInterruptOnConversionCompleted = false,
    };
    ADC_SetChannelConfig(self->adc, (uint32_t)self->channel_group, &channel_config);

    // Wait for conversion to finish
    while (!ADC_GetChannelStatusFlags(self->adc, (uint32_t)self->channel_group)) {
        // do nothing
    }

    // Measure input voltage
    uint32_t value = ADC_GetChannelConversionValue(self->adc, (uint32_t)self->channel_group);
    return value << (16 - self->bits) | value >> (2 * self->bits - 16);
}

void machine_adc_init(void) {
    for (int i = 1; i < sizeof(adc_bases) / sizeof(ADC_Type *); ++i) {
        ADC_Type *adc_instance = adc_bases[i];

        // Configure ADC perpheral
        adc_config_t config;
        ADC_GetDefaultConfig(&config);
        config.clockSource = kADC_ClockSourceIPGDiv2; // Set the clock to IPG/16
        config.clockDriver = kADC_ClockDriver8;
        ADC_Init(adc_instance, &config);

        // Perform calibration
        status_t calib_state = ADC_DoAutoCalibration(adc_instance);

        if (calib_state == kStatus_Fail) {
            mp_printf(&mp_plat_print, "Calibration for ADC Instance %d failed", i);
        }
    }
}
#endif

static mp_int_t mp_machine_adc_read_uv(machine_adc_obj_t *self) {
    return (uint64_t)ADC_UV_FULL_RANGE * mp_machine_adc_read_u16(self) / 65536;
}
