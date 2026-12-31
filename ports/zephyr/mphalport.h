#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/random/random.h>
#include <zephyr/cache.h>
#include "shared/runtime/interrupt_char.h"

#define MICROPY_BEGIN_ATOMIC_SECTION irq_lock
#define MICROPY_END_ATOMIC_SECTION irq_unlock

// Port level Wait-for-Event macro.
// Do not use this macro directly, include py/runtime.h and
// call mp_event_wait_indefinite() or mp_event_wait_ms(timeout).
#define MICROPY_INTERNAL_WFE(TIMEOUT_MS) \
    do {                                 \
        if ((TIMEOUT_MS) < 0) { \
            mp_hal_wait_event(true, NULL, (uint32_t)-1); \
        } else { \
            mp_hal_wait_event(true, NULL, (TIMEOUT_MS)); \
        } \
    } while (0)

void mp_hal_init(void);
void mp_hal_wait_event(bool exit_on_event, struct k_sem *sem, uint32_t timeout_ms);

static inline mp_uint_t mp_hal_ticks_us(void) {
    #ifdef CONFIG_TIMER_HAS_64BIT_CYCLE_COUNTER
    // The 32-bit cycle counter overflows before MICROPY_PY_TIME_TICKS_PERIOD, eg after 28
    // seconds at 150MHz, which would make ticks_us() jump back to 0.
    return k_cyc_to_us_floor64(k_cycle_get_64());
    #else
    return k_cyc_to_us_floor64(k_cycle_get_32());
    #endif
}

static inline mp_uint_t mp_hal_ticks_ms(void) {
    return k_uptime_get();
}

static inline mp_uint_t mp_hal_ticks_cpu(void) {
    // ticks_cpu() is defined as using the highest-resolution timing source
    // in the system. This is usually a CPU clock, but doesn't have to be,
    // here we just use Zephyr hi-res timer.
    return k_cycle_get_32();
}

static inline void mp_hal_delay_us(mp_uint_t delay) {
    k_busy_wait(delay);
}

static inline void mp_hal_delay_ms(mp_uint_t delay) {
    mp_hal_wait_event(false, NULL, delay);
}

static inline uint64_t mp_hal_time_ns(void) {
    return k_ticks_to_ns_near64(k_uptime_ticks());
}

#define mp_hal_delay_us_fast(us)   (mp_hal_delay_us(us))

// C-level pin HAL

#include "modmachine.h"

#define MP_HAL_PIN_FMT "%u"
#define mp_hal_pin_obj_t const machine_pin_obj_t *

mp_hal_pin_obj_t mp_hal_get_pin_obj(mp_obj_t pin_in);

static inline unsigned int mp_hal_pin_name(mp_hal_pin_obj_t pin) {
    // TODO make it include the port
    return pin->pin;
}

static inline void mp_hal_pin_input(mp_hal_pin_obj_t pin) {
    (void)gpio_pin_configure(pin->port, pin->pin, GPIO_INPUT);
}

static inline void mp_hal_pin_output(mp_hal_pin_obj_t pin) {
    if (gpio_pin_configure(pin->port, pin->pin, GPIO_OUTPUT | GPIO_INPUT) == -ENOTSUP) {
        // If GPIO_OUTPUT|GPIO_INPUT is not supported (eg frdm_k64f) then try just GPIO_OUTPUT.
        (void)gpio_pin_configure(pin->port, pin->pin, GPIO_OUTPUT);
    }
}

static inline void mp_hal_pin_open_drain(mp_hal_pin_obj_t pin) {
    if (gpio_pin_configure(pin->port, pin->pin, GPIO_OUTPUT | GPIO_INPUT | GPIO_OPEN_DRAIN) == -ENOTSUP) {
        // If GPIO_OUTPUT|GPIO_INPUT is not supported (eg frdm_k64f) then try just GPIO_OUTPUT.
        (void)gpio_pin_configure(pin->port, pin->pin, GPIO_OUTPUT | GPIO_OPEN_DRAIN);
    }
}

static inline int mp_hal_pin_read(mp_hal_pin_obj_t pin) {
    return gpio_pin_get_raw(pin->port, pin->pin);
}

static inline void mp_hal_pin_write(mp_hal_pin_obj_t pin, int v) {
    (void)gpio_pin_set_raw(pin->port, pin->pin, v);
}

static inline void mp_hal_pin_od_low(mp_hal_pin_obj_t pin) {
    (void)gpio_pin_set_raw(pin->port, pin->pin, 0);
}

static inline void mp_hal_pin_od_high(mp_hal_pin_obj_t pin) {
    (void)gpio_pin_set_raw(pin->port, pin->pin, 1);
}

// Provide cache clean when possible.
#ifdef CONFIG_CACHE_MANAGEMENT
#define MP_HAL_CLEAN_DCACHE(fun_data, fun_len) \
    if (sys_cache_data_flush_and_invd_range((void *)fun_data, fun_len) != 0) {   \
        sys_cache_data_flush_and_invd_all();                                     \
    }
#endif

#if CONFIG_HARDWARE_DEVICE_CS_GENERATOR || CONFIG_PSA_CSPRNG_GENERATOR
static inline void mp_hal_get_random(size_t n, uint8_t *buf) {
    sys_csrand_get(buf, n);
}
#endif
