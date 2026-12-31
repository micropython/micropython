/*
 * This file is part of the MicroPython project, http://micropython.org/
 *
 * The MIT License (MIT)
 *
 * Copyright (c) 2019 Jim Mussared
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
#include "py/mperrno.h"
#include "py/mphal.h"

#if MICROPY_PY_BLUETOOTH && MICROPY_BLUETOOTH_NIMBLE

#define DEBUG_printf(...) // printf("nimble (esp32): " __VA_ARGS__)

#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"

#include "extmod/nimble/modbluetooth_nimble.h"

#if CONFIG_ESP_HOSTED_ENABLED
#include "esp_log.h"
#include "esp_hosted.h"

static const char *TAG = "nimble";
#endif

static void ble_host_task(void *param) {
    DEBUG_printf("ble_host_task\n");
    nimble_port_run(); // This function will return only when nimble_port_stop() is executed.
    nimble_port_freertos_deinit();
}

int mp_bluetooth_nimble_port_hci_init(void) {
    // On ESP-IDF the standard nimble_port_init() function calls
    // esp_nimble_init() which initialises the HCI

    #if CONFIG_ESP_HOSTED_ENABLED
    // The BT controller runs on the ESP-Hosted co-processor. Since ESP-Hosted
    // v2.5.2 it is disabled by default and has to be enabled by the host
    // before the BT host stack is initialised.
    int ret = esp_hosted_connect_to_slave();
    if (ret != 0) {
        ESP_LOGE(TAG, "esp_hosted_connect_to_slave failed: %d", ret);
        return MP_EIO;
    }
    esp_err_t err = esp_hosted_bt_controller_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_hosted_bt_controller_init failed: %d", err);
        return MP_EIO;
    }
    err = esp_hosted_bt_controller_enable();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_hosted_bt_controller_enable failed: %d", err);
        return MP_EIO;
    }
    #endif

    return 0;
}

void mp_bluetooth_nimble_port_hci_deinit(void) {
    // As above, this is handled by ESP-IDF nimble_port_deinit()
    // (called below)

    #if CONFIG_ESP_HOSTED_ENABLED
    // Disable the BT controller on the ESP-Hosted co-processor, but keep its
    // memory so that it can be enabled again.
    esp_hosted_bt_controller_disable();
    esp_hosted_bt_controller_deinit(false);
    #endif
}

void mp_bluetooth_nimble_port_start(void) {
    DEBUG_printf("mp_bluetooth_nimble_port_start\n");
    nimble_port_freertos_init(ble_host_task);
}

int mp_bluetooth_nimble_port_shutdown(void) {
    DEBUG_printf("mp_bluetooth_nimble_port_shutdown\n");

    #if MICROPY_PY_BLUETOOTH_USE_SYNC_EVENTS_WITH_INTERLOCK
    // Release the GIL so any callbacks can run during the shutdown calls below.
    MP_THREAD_GIL_EXIT();
    #endif

    // Despite the name, these is an ESP32-specific (no other NimBLE ports have these functions).
    // Calls ble_hs_stop() and waits for stack shutdown.
    nimble_port_stop();

    // Shuts down the event queue.
    nimble_port_deinit();

    #if MICROPY_PY_BLUETOOTH_USE_SYNC_EVENTS_WITH_INTERLOCK
    MP_THREAD_GIL_ENTER();
    #endif

    // Mark stack as shutdown.
    mp_bluetooth_nimble_ble_state = MP_BLUETOOTH_NIMBLE_BLE_STATE_OFF;

    return 0;
}

#endif
