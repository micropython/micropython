/*
 * This file is part of the MicroPython project, http://micropython.org/
 *
 * The MIT License (MIT)
 *
 * Copyright (c) 2021 Damien P. George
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
#include "py/mphal.h"
#include "extmod/modmachine.h"

static struct k_poll_signal wait_signal;

void mp_hal_init(void) {
    k_poll_signal_init(&wait_signal);
}

void mp_hal_signal_event(void) {
    k_poll_signal_raise(&wait_signal, 0);
}

// Wait for an event or semaphore to be set, with a timeout.
// Arguments:
// - exit_on_event: set to true to exit on any event signalled via `mp_hal_signal_event()`
// - sem: set to a semaphore to exit when that semaphore is set
// - timeout_ms: maximum time to wait, or -1 to wait forever
void mp_hal_wait_event(bool exit_on_event, struct k_sem *sem, uint32_t timeout_ms) {
    mp_uint_t t0 = mp_hal_ticks_ms();
    for (;;) {
        mp_handle_pending(MP_HANDLE_PENDING_CALLBACKS_AND_EXCEPTIONS);
        // The kernel links these events into its wait queues, so they must not be shared
        // between threads.
        struct k_poll_event wait_events[2];
        k_poll_event_init(&wait_events[0], K_POLL_TYPE_SIGNAL, K_POLL_MODE_NOTIFY_ONLY, &wait_signal);
        if (sem) {
            k_poll_event_init(&wait_events[1], K_POLL_TYPE_SEM_AVAILABLE, K_POLL_MODE_NOTIFY_ONLY, sem);
        }
        k_timeout_t wait;
        uint32_t dt = mp_hal_ticks_ms() - t0;
        if (timeout_ms == (uint32_t)-1) {
            wait = K_FOREVER;
        } else {
            wait = K_MSEC((timeout_ms > dt) ? (timeout_ms - dt) : 0);
        }
        MP_THREAD_GIL_EXIT();
        k_poll(wait_events, sem ? 2 : 1, wait);
        MP_THREAD_GIL_ENTER();
        if (wait_events[0].state == K_POLL_STATE_SIGNALED) {
            wait_signal.signaled = 0;
            if (exit_on_event) {
                return;
            }
        } else if (sem && wait_events[1].state == K_POLL_STATE_SEM_AVAILABLE) {
            return;
        }
        dt = mp_hal_ticks_ms() - t0;
        if (dt >= timeout_ms) {
            return;
        }
    }
}

mp_hal_pin_obj_t mp_hal_get_pin_obj(mp_obj_t pin_in) {
    if (mp_obj_is_type(pin_in, &machine_pin_type)) {
        return MP_OBJ_TO_PTR(pin_in);
    }
    mp_raise_ValueError(MP_ERROR_TEXT("invalid pin"));
}
