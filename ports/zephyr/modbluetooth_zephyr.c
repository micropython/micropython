/*
 * This file is part of the MicroPython project, http://micropython.org/
 *
 * The MIT License (MIT)
 *
 * Copyright (c) 2019-2021 Damien P. George
 * Copyright (c) 2019-2020 Jim Mussared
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

#if MICROPY_PY_BLUETOOTH

#include <zephyr/types.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/att.h>
#include <zephyr/sys/byteorder.h>
#include "extmod/modbluetooth.h"

#if defined(CONFIG_BT_STM32_IPM_FW_CHECK_STRICT)
#include "shci.h"
#endif

#define DEBUG_printf(...) // printk("BLE: " __VA_ARGS__)

#define BLE_HCI_SCAN_ITVL_MIN 0x10
#define BLE_HCI_SCAN_ITVL_MAX 0xffff
#define BLE_HCI_SCAN_WINDOW_MIN 0x10
#define BLE_HCI_SCAN_WINDOW_MAX 0xffff

#define ERRNO_BLUETOOTH_NOT_ACTIVE MP_ENODEV

#define MP_BLUETOOTH_ZEPHYR_MAX_SERVICES            (8)

// Maximum number of indications waiting for an acknowledgement.
#define MP_BLUETOOTH_ZEPHYR_MAX_INDICATIONS         (4)

// Maximum time to wait for the connections to close when deactivating BLE.
#define MP_BLUETOOTH_ZEPHYR_DISCONNECT_TIMEOUT_MS   (2000)

// Maximum time the Bluetooth thread waits for the _IRQ_GATTS_READ_REQUEST handler.
#define MP_BLUETOOTH_ZEPHYR_READ_REQUEST_TIMEOUT_MS (1000)

// Unit of the connection interval.
#define MP_BLUETOOTH_ZEPHYR_CONN_ITVL_US            (1250)

// Maximum number of concurrent GATT client operations (discover, read, write with response).
#define MP_BLUETOOTH_ZEPHYR_MAX_GATTC_OPS           (4)

// Opcode of an indication in the ATT protocol.
#define MP_BLUETOOTH_ZEPHYR_ATT_OP_INDICATE         (0x1d)

/* This masks Permission bits from GATT API */
#define GATT_PERM_MASK  (BT_GATT_PERM_READ | \
    BT_GATT_PERM_READ_AUTHEN | \
    BT_GATT_PERM_READ_ENCRYPT | \
    BT_GATT_PERM_WRITE | \
    BT_GATT_PERM_WRITE_AUTHEN | \
    BT_GATT_PERM_WRITE_ENCRYPT | \
    BT_GATT_PERM_PREPARE_WRITE)

#define GATT_PERM_ENC_READ_MASK     (BT_GATT_PERM_READ_ENCRYPT | \
    BT_GATT_PERM_READ_AUTHEN)

#define GATT_PERM_ENC_WRITE_MASK    (BT_GATT_PERM_WRITE_ENCRYPT | \
    BT_GATT_PERM_WRITE_AUTHEN)

enum {
    MP_BLUETOOTH_ZEPHYR_BLE_STATE_OFF,
    MP_BLUETOOTH_ZEPHYR_BLE_STATE_ACTIVE,
    MP_BLUETOOTH_ZEPHYR_BLE_STATE_SUSPENDED,
};

enum {
    MP_BLUETOOTH_ZEPHYR_GAP_SCAN_STATE_INACTIVE,
    MP_BLUETOOTH_ZEPHYR_GAP_SCAN_STATE_DEACTIVATING,
    MP_BLUETOOTH_ZEPHYR_GAP_SCAN_STATE_ACTIVE,
};

union uuid_u {
    struct bt_uuid uuid;
    struct bt_uuid_16 u16;
    struct bt_uuid_32 u32;
    struct bt_uuid_128 u128;
};

struct add_characteristic {
    uint8_t properties;
    uint8_t permissions;
    const struct bt_uuid *uuid;
};

struct add_descriptor {
    uint8_t permissions;
    const struct bt_uuid *uuid;
};

typedef struct _mp_bt_zephyr_conn_t {
    struct bt_conn *conn;
    struct _mp_bt_zephyr_conn_t *next;
} mp_bt_zephyr_conn_t;

typedef struct _mp_bluetooth_zephyr_root_pointers_t {
    // list of objects to be tracked by the gc
    mp_obj_t objs_list;

    // Characteristic (and descriptor) value storage.
    mp_gatts_db_t gatts_db;

    // Service definitions.
    size_t n_services;
    struct bt_gatt_service *services[MP_BLUETOOTH_ZEPHYR_MAX_SERVICES];

    // active connections
    mp_bt_zephyr_conn_t *connections;

    #if MICROPY_PY_BLUETOOTH_ENABLE_CENTRAL_MODE
    // Set while connecting to a peripheral.
    mp_bt_zephyr_conn_t *connecting;
    #endif
} mp_bluetooth_zephyr_root_pointers_t;

static int mp_bluetooth_zephyr_ble_state;

#if MICROPY_PY_BLUETOOTH_ENABLE_CENTRAL_MODE
static int mp_bluetooth_zephyr_gap_scan_state;
static struct k_timer mp_bluetooth_zephyr_gap_scan_timer;
static struct bt_le_scan_cb mp_bluetooth_zephyr_gap_scan_cb_struct;
static bt_addr_le_t mp_bt_zephyr_connecting_addr;
#endif

static K_SEM_DEFINE(mp_bt_zephyr_read_request_sem, 0, 1);
static volatile uint16_t mp_bt_zephyr_read_request_id;
static volatile mp_int_t mp_bt_zephyr_read_request_result;

static struct bt_data bt_ad_data[8];
static size_t bt_ad_len = 0;
static struct bt_data bt_sd_data[8];
static size_t bt_sd_len = 0;

static mp_bt_zephyr_conn_t *mp_bt_zephyr_next_conn;

// Zephyr accesses these parameters until the indication completed.
// An entry is free if attr is NULL.
static struct bt_gatt_indicate_params mp_bt_zephyr_indicate_params[MP_BLUETOOTH_ZEPHYR_MAX_INDICATIONS];

static mp_bt_zephyr_conn_t *mp_bt_zephyr_find_connection(uint16_t conn_handle);
static void mp_bt_zephyr_insert_connection(mp_bt_zephyr_conn_t *connection);
static bool mp_bt_zephyr_remove_connection(struct bt_conn *conn);
static void mp_bt_zephyr_connected(struct bt_conn *connected, uint8_t err);
static void reverse_addr_byte_order(uint8_t *addr_out, const bt_addr_le_t *addr_in);
static void mp_bt_zephyr_disconnected(struct bt_conn *disconn, uint8_t reason);
static struct bt_uuid *create_zephyr_uuid(const mp_obj_bluetooth_uuid_t *uuid);
static void gatt_db_add(const struct bt_gatt_attr *pattern, struct bt_gatt_attr *attr, size_t user_data_len);
static void add_service(const struct bt_uuid *u, struct bt_gatt_attr *attr);
static void add_characteristic(struct add_characteristic *ch, struct bt_gatt_attr *attr_chrc, struct bt_gatt_attr *attr_value);
static void add_ccc(struct bt_gatt_attr *attr, struct bt_gatt_attr *attr_desc);
static void add_cep(const struct bt_gatt_attr *attr_chrc, struct bt_gatt_attr *attr_desc);
static void add_descriptor(struct bt_gatt_attr *chrc, struct add_descriptor *d, struct bt_gatt_attr *attr_desc);
static void mp_bt_zephyr_gatt_indicate_done(struct bt_conn *conn, struct bt_gatt_indicate_params *params, uint8_t err);
static int mp_bt_zephyr_gatt_indicate(struct bt_conn *conn, const struct bt_gatt_attr *attr, const uint8_t *value, size_t value_len);
static struct bt_gatt_attr *mp_bt_zephyr_find_attr_by_handle(uint16_t value_handle);

static struct bt_conn_cb mp_bt_zephyr_conn_callbacks = {
    .connected = mp_bt_zephyr_connected,
    .disconnected = mp_bt_zephyr_disconnected,
};

static void mp_bt_zephyr_att_mtu_updated(struct bt_conn *conn, uint16_t tx, uint16_t rx) {
    if (!mp_bluetooth_is_active()) {
        return;
    }
    for (mp_bt_zephyr_conn_t *connection = MP_STATE_PORT(bluetooth_zephyr_root_pointers)->connections; connection != NULL; connection = connection->next) {
        if (connection->conn == conn) {
            mp_bluetooth_gatts_on_mtu_exchanged(bt_conn_index(conn), MIN(tx, rx));
            return;
        }
    }
    // Zephyr also reports the default MTU, before the connected callback.  This is not an exchange.
}

static struct bt_gatt_cb mp_bt_zephyr_gatt_callbacks = {
    .att_mtu_updated = mp_bt_zephyr_att_mtu_updated,
};

static mp_bt_zephyr_conn_t *mp_bt_zephyr_find_connection(uint16_t conn_handle) {
    for (mp_bt_zephyr_conn_t *connection = MP_STATE_PORT(bluetooth_zephyr_root_pointers)->connections; connection != NULL; connection = connection->next) {
        if (connection->conn && bt_conn_index(connection->conn) == conn_handle) {
            return connection;
        }
    }
    return NULL;
}

static void mp_bt_zephyr_insert_connection(mp_bt_zephyr_conn_t *connection) {
    connection->next = MP_STATE_PORT(bluetooth_zephyr_root_pointers)->connections;
    MP_STATE_PORT(bluetooth_zephyr_root_pointers)->connections = connection;
}

// Returns false if the connection is not known.
static bool mp_bt_zephyr_remove_connection(struct bt_conn *conn) {
    if (MP_STATE_PORT(bluetooth_zephyr_root_pointers) == NULL) {
        return false;
    }
    mp_bt_zephyr_conn_t **link = &MP_STATE_PORT(bluetooth_zephyr_root_pointers)->connections;
    for (; *link != NULL; link = &(*link)->next) {
        if ((*link)->conn == conn) {
            // unlink this item and the gc will eventually collect it
            *link = (*link)->next;
            return true;
        }
    }
    return false;
}

static void mp_bt_zephyr_connected(struct bt_conn *conn, uint8_t err) {
    struct bt_conn_info info;
    bt_conn_get_info(conn, &info);

    // Take the connection structure which was allocated when advertising or connecting was started.
    mp_bt_zephyr_conn_t *connection = mp_bt_zephyr_next_conn;
    uint16_t event_connect = MP_BLUETOOTH_IRQ_CENTRAL_CONNECT;
    uint16_t event_disconnect = MP_BLUETOOTH_IRQ_CENTRAL_DISCONNECT;
    #if MICROPY_PY_BLUETOOTH_ENABLE_CENTRAL_MODE
    if (info.role == BT_CONN_ROLE_CENTRAL) {
        event_connect = MP_BLUETOOTH_IRQ_PERIPHERAL_CONNECT;
        event_disconnect = MP_BLUETOOTH_IRQ_PERIPHERAL_DISCONNECT;
        connection = NULL;
        if (MP_STATE_PORT(bluetooth_zephyr_root_pointers) != NULL) {
            connection = MP_STATE_PORT(bluetooth_zephyr_root_pointers)->connecting;
        }
    }
    #endif

    uint8_t addr[6] = {0};
    if (!mp_bluetooth_is_active() || (!err && connection == NULL)) {
        // BLE was deactivated, or the services were registered again, in the meantime.
        if (!err) {
            bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
        }
    } else if (err) {
        DEBUG_printf("Connection failed (role %d err %u)\n", info.role, err);
        mp_bluetooth_gap_on_connected_disconnected(event_disconnect, 0xffff, 0xff, addr);
    } else {
        DEBUG_printf("Connected with index %d role %d\n", bt_conn_index(conn), info.role);
        connection->conn = bt_conn_ref(conn);
        // Insert it first, the IRQ handler may use the connection or deactivate BLE.
        mp_bt_zephyr_insert_connection(connection);
        reverse_addr_byte_order(addr, info.le.dst);
        mp_bluetooth_gap_on_connected_disconnected(event_connect, bt_conn_index(conn), info.le.dst->type, addr);
        if (info.role == BT_CONN_ROLE_PERIPHERAL) {
            mp_bt_zephyr_next_conn = NULL;
        }
    }

    #if MICROPY_PY_BLUETOOTH_ENABLE_CENTRAL_MODE
    if (info.role == BT_CONN_ROLE_CENTRAL && MP_STATE_PORT(bluetooth_zephyr_root_pointers) != NULL) {
        MP_STATE_PORT(bluetooth_zephyr_root_pointers)->connecting = NULL;
    }
    #endif
}

static void mp_bt_zephyr_disconnected(struct bt_conn *conn, uint8_t reason) {
    struct bt_conn_info info;
    bt_conn_get_info(conn, &info);
    uint16_t conn_handle = bt_conn_index(conn);
    DEBUG_printf("Disconnected (index %d role %d reason %u)\n", conn_handle, info.role, reason);
    if (!mp_bt_zephyr_remove_connection(conn)) {
        // Not referenced, see mp_bt_zephyr_connected() and mp_bt_zephyr_disconnect_all().
        return;
    }
    uint8_t addr[6];
    reverse_addr_byte_order(addr, info.le.dst);
    uint8_t addr_type = info.le.dst->type;
    bt_conn_unref(conn);
    if (!mp_bluetooth_is_active()) {
        // Disconnected by mp_bluetooth_deinit().
        return;
    }
    mp_bluetooth_gap_on_connected_disconnected(
        info.role == BT_CONN_ROLE_CENTRAL ? MP_BLUETOOTH_IRQ_PERIPHERAL_DISCONNECT : MP_BLUETOOTH_IRQ_CENTRAL_DISCONNECT,
        conn_handle, addr_type, addr);
}

static bool mp_bt_zephyr_has_connections(void) {
    mp_bluetooth_zephyr_root_pointers_t *root = MP_STATE_PORT(bluetooth_zephyr_root_pointers);
    #if MICROPY_PY_BLUETOOTH_ENABLE_CENTRAL_MODE
    if (root->connecting != NULL) {
        return true;
    }
    #endif
    return root->connections != NULL;
}

// Close all connections and wait until they are closed.
static void mp_bt_zephyr_disconnect_all(void) {
    mp_bluetooth_zephyr_root_pointers_t *root = MP_STATE_PORT(bluetooth_zephyr_root_pointers);

    for (mp_bt_zephyr_conn_t *connection = root->connections; connection != NULL; connection = connection->next) {
        bt_conn_disconnect(connection->conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
    }

    // Don't use mp_hal_delay_ms(): it may raise, but this is also called by a soft reset.
    uint32_t t0 = mp_hal_ticks_ms();
    while (mp_bt_zephyr_has_connections() && mp_hal_ticks_ms() - t0 < MP_BLUETOOTH_ZEPHYR_DISCONNECT_TIMEOUT_MS) {
        MP_THREAD_GIL_EXIT();
        k_msleep(5);
        MP_THREAD_GIL_ENTER();
    }

    // Timeout: Give up the remaining connections, Zephyr closes them later.
    while (root->connections != NULL) {
        struct bt_conn *conn = root->connections->conn;
        root->connections = root->connections->next;
        bt_conn_unref(conn);
    }
}

static int bt_err_to_errno(int err) {
    // Zephyr uses errno codes directly, but they are negative.
    return -err;
}

#if defined(CONFIG_BT_STM32_IPM_FW_CHECK_STRICT)
// On STM32WB the Bluetooth controller runs on CPU2 and has its own firmware.
// Zephyr refuses to start Bluetooth if this firmware doesn't have the expected
// version, but only reports it in the log.  Raise a descriptive exception instead.
static void check_stm32wb_wireless_fw(int err) {
    WirelessFwInfo_t info;
    if (SHCI_GetWirelessFwInfo(&info) != SHCI_Success) {
        return;
    }
    uint32_t found = info.VersionMajor << 16 | info.VersionMinor << 8 | info.VersionSub;
    uint32_t expected = CONFIG_BT_FW_EXPECTED_VERSION_MAJOR << 16
        | CONFIG_BT_FW_EXPECTED_VERSION_MINOR << 8 | CONFIG_BT_FW_EXPECTED_VERSION_SUB;
    if (found == expected) {
        return;
    }
    vstr_t vstr;
    vstr_init(&vstr, 80);
    vstr_printf(&vstr, "CPU2 Bluetooth firmware v%u.%u.%u too %s, requires v%u.%u.%u",
        info.VersionMajor, info.VersionMinor, info.VersionSub,
        found < expected ? "old" : "new",
        CONFIG_BT_FW_EXPECTED_VERSION_MAJOR, CONFIG_BT_FW_EXPECTED_VERSION_MINOR,
        CONFIG_BT_FW_EXPECTED_VERSION_SUB);
    mp_obj_t args[2] = { MP_OBJ_NEW_SMALL_INT(err), mp_obj_new_str_from_vstr(&vstr) };
    nlr_raise(mp_obj_new_exception_args(&mp_type_OSError, 2, args));
}
#endif

// modbluetooth (and the layers above it) work in BE for addresses, Zephyr works in LE.
static void reverse_addr_byte_order(uint8_t *addr_out, const bt_addr_le_t *addr_in) {
    for (int i = 0; i < 6; ++i) {
        addr_out[i] = addr_in->a.val[5 - i];
    }
}

#if MICROPY_PY_BLUETOOTH_ENABLE_CENTRAL_MODE
void gap_scan_cb_recv(const struct bt_le_scan_recv_info *info, struct net_buf_simple *buf) {
    DEBUG_printf("gap_scan_cb_recv: adv_type=%d\n", info->adv_type);

    if (!mp_bluetooth_is_active()) {
        return;
    }

    if (mp_bluetooth_zephyr_gap_scan_state != MP_BLUETOOTH_ZEPHYR_GAP_SCAN_STATE_ACTIVE) {
        return;
    }

    uint8_t addr[6];
    reverse_addr_byte_order(addr, info->addr);
    mp_bluetooth_gap_on_scan_result(info->addr->type, addr, info->adv_type, info->rssi, buf->data, buf->len);
}

static mp_obj_t gap_scan_stop(mp_obj_t unused) {
    (void)unused;
    mp_bluetooth_gap_scan_stop();
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(gap_scan_stop_obj, gap_scan_stop);

void gap_scan_cb_timeout(struct k_timer *timer_id) {
    DEBUG_printf("gap_scan_cb_timeout\n");
    // Cannot call bt_le_scan_stop from a timer callback because this callback may be
    // preempting the BT stack.  So schedule it to be called from the main thread.
    while (!mp_sched_schedule(MP_OBJ_FROM_PTR(&gap_scan_stop_obj), mp_const_none)) {
        k_yield();
    }
    // Indicate scanning has stopped so that no more scan result events are generated
    // (they may still come in until bt_le_scan_stop is called by gap_scan_stop).
    mp_bluetooth_zephyr_gap_scan_state = MP_BLUETOOTH_ZEPHYR_GAP_SCAN_STATE_DEACTIVATING;
}
#endif

// ----------------------------------------------------------------------------
// Read requests: The Bluetooth thread waits until the main thread called the
// Python handler.
// ----------------------------------------------------------------------------

uint16_t mp_bluetooth_gatts_read_request_begin(void) {
    // Invalidate the previous request before resetting the semaphore.
    uint16_t request_id = ++mp_bt_zephyr_read_request_id;
    mp_bt_zephyr_read_request_result = MP_BLUETOOTH_GATTS_NO_ERROR;
    k_sem_reset(&mp_bt_zephyr_read_request_sem);
    return request_id;
}

mp_int_t mp_bluetooth_gatts_read_request_wait(uint16_t request_id) {
    (void)request_id;
    // The main thread may be busy, or be waiting for the Bluetooth thread: The timeout
    // ensures progress, the read is then answered with the value of the local database.
    if (k_sem_take(&mp_bt_zephyr_read_request_sem, K_MSEC(MP_BLUETOOTH_ZEPHYR_READ_REQUEST_TIMEOUT_MS)) != 0) {
        return MP_BLUETOOTH_GATTS_NO_ERROR;
    }
    return mp_bt_zephyr_read_request_result;
}

void mp_bluetooth_gatts_read_request_done(uint16_t request_id, mp_int_t result) {
    if (request_id == mp_bt_zephyr_read_request_id) {
        mp_bt_zephyr_read_request_result = result;
        k_sem_give(&mp_bt_zephyr_read_request_sem);
    }
}

int mp_bluetooth_init(void) {
    DEBUG_printf("mp_bluetooth_init\n");

    // Clean up if necessary.
    mp_bluetooth_deinit();

    // Allocate memory for state.
    MP_STATE_PORT(bluetooth_zephyr_root_pointers) = m_new0(mp_bluetooth_zephyr_root_pointers_t, 1);
    mp_bluetooth_gatts_db_create(&MP_STATE_PORT(bluetooth_zephyr_root_pointers)->gatts_db);

    MP_STATE_PORT(bluetooth_zephyr_root_pointers)->connections = NULL;
    mp_bt_zephyr_next_conn = NULL;

    MP_STATE_PORT(bluetooth_zephyr_root_pointers)->objs_list = mp_obj_new_list(0, NULL);

    #if MICROPY_PY_BLUETOOTH_ENABLE_CENTRAL_MODE
    mp_bluetooth_zephyr_gap_scan_state = MP_BLUETOOTH_ZEPHYR_GAP_SCAN_STATE_INACTIVE;
    k_timer_init(&mp_bluetooth_zephyr_gap_scan_timer, gap_scan_cb_timeout, NULL);
    mp_bluetooth_zephyr_gap_scan_cb_struct.recv = gap_scan_cb_recv;
    mp_bluetooth_zephyr_gap_scan_cb_struct.timeout = NULL; // currently not implemented in Zephyr
    bt_le_scan_cb_register(&mp_bluetooth_zephyr_gap_scan_cb_struct);
    #endif

    if (mp_bluetooth_zephyr_ble_state == MP_BLUETOOTH_ZEPHYR_BLE_STATE_OFF) {

        bt_conn_cb_register(&mp_bt_zephyr_conn_callbacks);

        // bt_enable can only be called once.
        int ret = bt_enable(NULL);
        if (ret) {
            #if defined(CONFIG_BT_STM32_IPM_FW_CHECK_STRICT)
            if (ret == -ENODEV) {
                check_stm32wb_wireless_fw(bt_err_to_errno(ret));
            }
            #endif
            return bt_err_to_errno(ret);
        }

        bt_gatt_cb_register(&mp_bt_zephyr_gatt_callbacks);
    }

    mp_bluetooth_zephyr_ble_state = MP_BLUETOOTH_ZEPHYR_BLE_STATE_ACTIVE;

    DEBUG_printf("mp_bluetooth_init: ready\n");

    return 0;
}

int mp_bluetooth_deinit(void) {
    DEBUG_printf("mp_bluetooth_deinit %d\n", mp_bluetooth_zephyr_ble_state);
    if (mp_bluetooth_zephyr_ble_state == MP_BLUETOOTH_ZEPHYR_BLE_STATE_OFF
        || mp_bluetooth_zephyr_ble_state == MP_BLUETOOTH_ZEPHYR_BLE_STATE_SUSPENDED) {
        return 0;
    }

    mp_bluetooth_gap_advertise_stop();

    #if MICROPY_PY_BLUETOOTH_ENABLE_CENTRAL_MODE
    mp_bluetooth_gap_scan_stop();
    mp_bluetooth_gap_peripheral_connect_cancel();
    bt_le_scan_cb_unregister(&mp_bluetooth_zephyr_gap_scan_cb_struct);
    #endif

    // There is no way to turn off the BT stack in Zephyr, so just set the
    // state as suspended so it can be correctly reactivated later.
    mp_bluetooth_zephyr_ble_state = MP_BLUETOOTH_ZEPHYR_BLE_STATE_SUSPENDED;

    // The Bluetooth thread may be waiting for a read request handler.
    k_sem_give(&mp_bt_zephyr_read_request_sem);

    // The callbacks access the root pointers, so close the connections before
    // the root pointers are cleared.
    mp_bt_zephyr_disconnect_all();

    #if CONFIG_BT_GATT_DYNAMIC_DB
    for (size_t i = 0; i < MP_STATE_PORT(bluetooth_zephyr_root_pointers)->n_services; ++i) {
        bt_gatt_service_unregister(MP_STATE_PORT(bluetooth_zephyr_root_pointers)->services[i]);
        MP_STATE_PORT(bluetooth_zephyr_root_pointers)->services[i] = NULL;
    }
    #endif

    MP_STATE_PORT(bluetooth_zephyr_root_pointers) = NULL;
    mp_bt_zephyr_next_conn = NULL;
    return 0;
}

bool mp_bluetooth_is_active(void) {
    return mp_bluetooth_zephyr_ble_state == MP_BLUETOOTH_ZEPHYR_BLE_STATE_ACTIVE;
}

void mp_bluetooth_get_current_address(uint8_t *addr_type, uint8_t *addr) {
    if (!mp_bluetooth_is_active()) {
        mp_raise_OSError(ERRNO_BLUETOOTH_NOT_ACTIVE);
    }
    bt_addr_le_t le_addr;
    size_t count = 1;
    bt_id_get(&le_addr, &count);
    if (count == 0) {
        mp_raise_OSError(EIO);
    }
    reverse_addr_byte_order(addr, &le_addr);
    *addr_type = le_addr.type;
}

void mp_bluetooth_set_address_mode(uint8_t addr_mode) {
    mp_raise_OSError(MP_EOPNOTSUPP);
}

size_t mp_bluetooth_gap_get_device_name(const uint8_t **buf) {
    const char *name = bt_get_name();
    *buf = (const uint8_t *)name;
    return strlen(name);
}

int mp_bluetooth_gap_set_device_name(const uint8_t *buf, size_t len) {
    char tmp_buf[CONFIG_BT_DEVICE_NAME_MAX + 1];
    if (len + 1 > sizeof(tmp_buf)) {
        return MP_EINVAL;
    }
    memcpy(tmp_buf, buf, len);
    tmp_buf[len] = '\0';
    return bt_err_to_errno(bt_set_name(tmp_buf));
}

// Zephyr takes advertising/scan data as an array of (type, len, payload) packets,
// and this function constructs such an array from raw advertising/scan data.
static void mp_bluetooth_prepare_bt_data(const uint8_t *data, size_t len, struct bt_data *bt_data, size_t *bt_len) {
    size_t i = 0;
    const uint8_t *d = data;
    while (d < data + len && i < *bt_len) {
        bt_data[i].type = d[1];
        bt_data[i].data_len = d[0] - 1;
        bt_data[i].data = &d[2];
        i += 1;
        d += 1 + d[0];
    }
    *bt_len = i;
}

int mp_bluetooth_gap_advertise_start(bool connectable, int32_t interval_us, const uint8_t *adv_data, size_t adv_data_len, const uint8_t *sr_data, size_t sr_data_len) {
    if (!mp_bluetooth_is_active()) {
        return ERRNO_BLUETOOTH_NOT_ACTIVE;
    }

    mp_bluetooth_gap_advertise_stop();

    if (adv_data) {
        bt_ad_len = MP_ARRAY_SIZE(bt_ad_data);
        mp_bluetooth_prepare_bt_data(adv_data, adv_data_len, bt_ad_data, &bt_ad_len);
    }

    if (sr_data) {
        bt_sd_len = MP_ARRAY_SIZE(bt_sd_data);
        mp_bluetooth_prepare_bt_data(sr_data, sr_data_len, bt_sd_data, &bt_sd_len);
    }

    struct bt_le_adv_param param = {
        .id = 0,
        .sid = 0,
        .secondary_max_skip = 0,
        .options = (connectable ? BT_LE_ADV_OPT_CONN : 0)
            | BT_LE_ADV_OPT_USE_IDENTITY
            | BT_LE_ADV_OPT_SCANNABLE,
        .interval_min = interval_us / 625,
        .interval_max = interval_us / 625 + 1, // min/max cannot be the same value
        .peer = NULL,
    };

    // pre-allocate a new connection structure as we cannot allocate this inside the connection callback
    mp_bt_zephyr_next_conn = m_new0(mp_bt_zephyr_conn_t, 1);
    mp_obj_list_append(MP_STATE_PORT(bluetooth_zephyr_root_pointers)->objs_list, MP_OBJ_FROM_PTR(mp_bt_zephyr_next_conn));

    return bt_err_to_errno(bt_le_adv_start(&param, bt_ad_data, bt_ad_len, bt_sd_data, bt_sd_len));
}

void mp_bluetooth_gap_advertise_stop(void) {
    // Note: bt_le_adv_stop returns 0 if adv is already stopped.
    int ret = bt_le_adv_stop();
    if (ret != 0) {
        mp_raise_OSError(bt_err_to_errno(ret));
    }
}

int mp_bluetooth_gatts_register_service_begin(bool append) {
    #if CONFIG_BT_GATT_DYNAMIC_DB

    if (!mp_bluetooth_is_active()) {
        return ERRNO_BLUETOOTH_NOT_ACTIVE;
    }

    if (append) {
        // Don't support append yet (modbluetooth.c doesn't support it yet anyway).
        return MP_EOPNOTSUPP;
    }

    // Unregister and unref any previous service definitions.
    for (size_t i = 0; i < MP_STATE_PORT(bluetooth_zephyr_root_pointers)->n_services; ++i) {
        bt_gatt_service_unregister(MP_STATE_PORT(bluetooth_zephyr_root_pointers)->services[i]);
        MP_STATE_PORT(bluetooth_zephyr_root_pointers)->services[i] = NULL;
    }
    MP_STATE_PORT(bluetooth_zephyr_root_pointers)->n_services = 0;

    // Reset the gatt characteristic value db.
    mp_bluetooth_gatts_db_reset(MP_STATE_PORT(bluetooth_zephyr_root_pointers)->gatts_db);
    MP_STATE_PORT(bluetooth_zephyr_root_pointers)->objs_list = mp_obj_new_list(0, NULL);
    mp_bt_zephyr_next_conn = NULL;

    return 0;

    #else
    return MP_EOPNOTSUPP;
    #endif
}

int mp_bluetooth_gatts_register_service_end(void) {
    return 0;
}

int mp_bluetooth_gatts_register_service(mp_obj_bluetooth_uuid_t *service_uuid, mp_obj_bluetooth_uuid_t **characteristic_uuids, uint16_t *characteristic_flags, mp_obj_bluetooth_uuid_t **descriptor_uuids, uint16_t *descriptor_flags, uint8_t *num_descriptors, uint16_t *handles, size_t num_characteristics) {
    #if CONFIG_BT_GATT_DYNAMIC_DB
    if (MP_STATE_PORT(bluetooth_zephyr_root_pointers)->n_services >= MP_BLUETOOTH_ZEPHYR_MAX_SERVICES) {
        return MP_E2BIG;
    }

    // first of all allocate the entire memory for all the attributes that this service is composed of
    // 1 for the service itself, 2 for each characteristic (the declaration and the value), and one for each descriptor
    size_t total_descriptors = 0;
    for (size_t i = 0; i < num_characteristics; ++i) {
        total_descriptors += num_descriptors[i];
        // we have to add the CCC manually
        if (characteristic_flags[i] & (MP_BLUETOOTH_CHARACTERISTIC_FLAG_NOTIFY | MP_BLUETOOTH_CHARACTERISTIC_FLAG_INDICATE)) {
            total_descriptors += 1;
        }
    }
    size_t total_attributes = 1 + (num_characteristics * 2) + total_descriptors;

    // allocate one extra so that we can know later where the final attribute is
    struct bt_gatt_attr *svc_attributes = m_new(struct bt_gatt_attr, total_attributes + 1);
    mp_obj_list_append(MP_STATE_PORT(bluetooth_zephyr_root_pointers)->objs_list, MP_OBJ_FROM_PTR(svc_attributes));

    size_t handle_index = 0;
    size_t descriptor_index = 0;
    size_t attr_index = 0;
    // bitfields of the attributes, should be more than enough for most applications
    uint64_t attrs_are_chrs = 0; // characteristic declarations
    uint64_t attrs_are_cccs = 0; // CCC descriptors which are added below

    add_service(create_zephyr_uuid(service_uuid), &svc_attributes[attr_index]);
    attr_index += 1;

    for (size_t i = 0; i < num_characteristics; ++i) {

        struct add_characteristic add_char;
        add_char.uuid = create_zephyr_uuid(characteristic_uuids[i]);
        add_char.permissions = 0;
        add_char.properties = 0;
        if (characteristic_flags[i] & MP_BLUETOOTH_CHARACTERISTIC_FLAG_READ) {
            add_char.permissions |= BT_GATT_PERM_READ;
            add_char.properties |= BT_GATT_CHRC_READ;
        }
        if (characteristic_flags[i] & MP_BLUETOOTH_CHARACTERISTIC_FLAG_NOTIFY) {
            add_char.properties |= BT_GATT_CHRC_NOTIFY;
        }
        if (characteristic_flags[i] & MP_BLUETOOTH_CHARACTERISTIC_FLAG_INDICATE) {
            add_char.properties |= BT_GATT_CHRC_INDICATE;
        }
        if (characteristic_flags[i] & (MP_BLUETOOTH_CHARACTERISTIC_FLAG_WRITE | MP_BLUETOOTH_CHARACTERISTIC_FLAG_WRITE_NO_RESPONSE)) {
            add_char.permissions |= BT_GATT_PERM_WRITE;
            add_char.properties |= (BT_GATT_CHRC_WRITE | BT_GATT_CHRC_WRITE_WITHOUT_RESP);
        }

        add_characteristic(&add_char, &svc_attributes[attr_index], &svc_attributes[attr_index + 1]);

        struct bt_gatt_attr *curr_char = &svc_attributes[attr_index];
        attrs_are_chrs |= (uint64_t)1 << attr_index;
        attr_index += 2; // declaration and value

        if (num_descriptors[i] > 0) {
            for (size_t j = 0; j < num_descriptors[i]; ++j) {

                struct add_descriptor add_desc;
                add_desc.uuid = create_zephyr_uuid(descriptor_uuids[descriptor_index]);
                add_desc.permissions = 0;
                if (descriptor_flags[descriptor_index] & MP_BLUETOOTH_CHARACTERISTIC_FLAG_READ) {
                    add_desc.permissions |= BT_GATT_PERM_READ;
                }
                if (descriptor_flags[descriptor_index] & (MP_BLUETOOTH_CHARACTERISTIC_FLAG_WRITE | MP_BLUETOOTH_CHARACTERISTIC_FLAG_WRITE_NO_RESPONSE)) {
                    add_desc.permissions |= BT_GATT_PERM_WRITE;
                }

                add_descriptor(curr_char, &add_desc, &svc_attributes[attr_index]);
                attr_index += 1;

                descriptor_index++;
            }
        }

        // to support indications and notifications we must add the CCC descriptor manually
        if (characteristic_flags[i] & (MP_BLUETOOTH_CHARACTERISTIC_FLAG_NOTIFY | MP_BLUETOOTH_CHARACTERISTIC_FLAG_INDICATE)) {
            struct add_descriptor add_desc;
            mp_obj_bluetooth_uuid_t ccc_uuid;
            ccc_uuid.base.type = &mp_type_bluetooth_uuid;
            ccc_uuid.data[0] = BT_UUID_GATT_CCC_VAL & 0xff;
            ccc_uuid.data[1] = (BT_UUID_GATT_CCC_VAL >> 8) & 0xff;
            ccc_uuid.type = MP_BLUETOOTH_UUID_TYPE_16;
            add_desc.uuid = create_zephyr_uuid(&ccc_uuid);
            add_desc.permissions = BT_GATT_PERM_READ | BT_GATT_PERM_WRITE;

            attrs_are_cccs |= (uint64_t)1 << attr_index;

            add_descriptor(curr_char, &add_desc, &svc_attributes[attr_index]);
            attr_index += 1;
        }
    }

    struct bt_gatt_service *service = m_new(struct bt_gatt_service, 1);
    mp_obj_list_append(MP_STATE_PORT(bluetooth_zephyr_root_pointers)->objs_list, MP_OBJ_FROM_PTR(service));
    service->attrs = svc_attributes;
    service->attr_count = attr_index;
    // invalidate the last attribute uuid pointer so that we new this is the end of attributes for this service
    svc_attributes[attr_index].uuid = NULL;

    // Note: advertising must be stopped for gatts registration to work

    int err = bt_gatt_service_register(service);
    if (err) {
        return bt_err_to_errno(err);
    }

    // now that the service has been registered, we can assign the handles for the characteristics and the descriptors
    // we are not interested in the handle of the service itself, so we start the loop from index 1
    for (int i = 1; i < total_attributes; i++) {
        struct bt_gatt_attr *attr = &svc_attributes[i];
        if ((attrs_are_chrs >> i) & 1) {
            // The handle of a characteristic is the handle of its value, not of its declaration.
            continue;
        }
        if ((attrs_are_cccs >> i) & 1) {
            // Not defined in Python: Only create a database entry.
            mp_bluetooth_gatts_db_create_entry(MP_STATE_PORT(bluetooth_zephyr_root_pointers)->gatts_db, attr->handle, 1);
            continue;
        }
        if (attr->user_data == NULL) {
            mp_bluetooth_gatts_db_create_entry(MP_STATE_PORT(bluetooth_zephyr_root_pointers)->gatts_db, attr->handle, MP_BLUETOOTH_DEFAULT_ATTR_LEN);
            mp_bluetooth_gatts_db_entry_t *entry = mp_bluetooth_gatts_db_lookup(MP_STATE_PORT(bluetooth_zephyr_root_pointers)->gatts_db, attr->handle);
            attr->user_data = entry->data;
        }
        handles[handle_index++] = attr->handle;
    }

    MP_STATE_PORT(bluetooth_zephyr_root_pointers)->services[MP_STATE_PORT(bluetooth_zephyr_root_pointers)->n_services++] = service;

    return 0;

    #else
    return MP_EOPNOTSUPP;
    #endif
}

int mp_bluetooth_gap_disconnect(uint16_t conn_handle) {
    if (!mp_bluetooth_is_active()) {
        return ERRNO_BLUETOOTH_NOT_ACTIVE;
    }
    mp_bt_zephyr_conn_t *connection = mp_bt_zephyr_find_connection(conn_handle);
    if (connection) {
        return bt_err_to_errno(bt_conn_disconnect(connection->conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN));
    }
    return MP_ENOENT;
}

int mp_bluetooth_gatts_read(uint16_t value_handle, const uint8_t **value, size_t *value_len) {
    if (!mp_bluetooth_is_active()) {
        return ERRNO_BLUETOOTH_NOT_ACTIVE;
    }
    return mp_bluetooth_gatts_db_read(MP_STATE_PORT(bluetooth_zephyr_root_pointers)->gatts_db, value_handle, value, value_len);
}

// Find the database entry of the CCC descriptor of a characteristic value.
static mp_bluetooth_gatts_db_entry_t *mp_bt_zephyr_find_ccc_entry(const struct bt_gatt_attr *attr_val) {
    if (attr_val == NULL) {
        return NULL;
    }
    for (const struct bt_gatt_attr *attr = attr_val + 1; attr->uuid != NULL && bt_uuid_cmp(attr->uuid, BT_UUID_GATT_CHRC) != 0; ++attr) {
        if (bt_uuid_cmp(attr->uuid, BT_UUID_GATT_CCC) == 0) {
            return mp_bluetooth_gatts_db_lookup(MP_STATE_PORT(bluetooth_zephyr_root_pointers)->gatts_db, attr->handle);
        }
    }
    return NULL;
}

int mp_bluetooth_gatts_write(uint16_t value_handle, const uint8_t *value, size_t value_len, bool send_update) {
    if (!mp_bluetooth_is_active()) {
        return ERRNO_BLUETOOTH_NOT_ACTIVE;
    }

    int err = mp_bluetooth_gatts_db_write(MP_STATE_PORT(bluetooth_zephyr_root_pointers)->gatts_db, value_handle, value, value_len);

    if ((err == 0) && send_update) {
        struct bt_gatt_attr *attr_val = mp_bt_zephyr_find_attr_by_handle(value_handle);
        mp_bluetooth_gatts_db_entry_t *ccc_entry = mp_bt_zephyr_find_ccc_entry(attr_val);

        if (ccc_entry && (ccc_entry->data[0] == BT_GATT_CCC_NOTIFY)) {
            err = bt_err_to_errno(bt_gatt_notify(NULL, attr_val, value, value_len));
        } else if (ccc_entry && (ccc_entry->data[0] == BT_GATT_CCC_INDICATE)) {
            err = mp_bt_zephyr_gatt_indicate(NULL, attr_val, value, value_len);
        }
    }
    return err;
}

static void mp_bt_zephyr_gatt_indicate_done(struct bt_conn *conn, struct bt_gatt_indicate_params *params, uint8_t err) {
    if (!mp_bluetooth_is_active()) {
        return;
    }
    mp_bluetooth_gatts_on_indicate_complete(bt_conn_index(conn), params->attr->handle, err);
}

static void mp_bt_zephyr_gatt_indicate_destroy(struct bt_gatt_indicate_params *params) {
    params->attr = NULL;
}

// If conn is NULL, all subscribed connections are indicated.
static int mp_bt_zephyr_gatt_indicate(struct bt_conn *conn, const struct bt_gatt_attr *attr, const uint8_t *value, size_t value_len) {
    for (size_t i = 0; i < MP_BLUETOOTH_ZEPHYR_MAX_INDICATIONS; ++i) {
        struct bt_gatt_indicate_params *params = &mp_bt_zephyr_indicate_params[i];
        if (params->attr != NULL) {
            continue;
        }
        *params = (struct bt_gatt_indicate_params) {
            .attr = attr,
            .func = mp_bt_zephyr_gatt_indicate_done,
            .destroy = mp_bt_zephyr_gatt_indicate_destroy,
            // Zephyr copies the data before bt_gatt_indicate() returns.
            .data = value,
            .len = value_len,
        };
        int err = bt_gatt_indicate(conn, params);
        if (err && (conn != NULL || params->_ref == 0)) {
            // Nothing was sent, so destroy will not be called.
            mp_bt_zephyr_gatt_indicate_destroy(params);
        }
        return bt_err_to_errno(err);
    }
    return MP_ENOMEM;
}

static ssize_t mp_bt_zephyr_gatts_attr_read(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf, uint16_t len, uint16_t offset) {
    DEBUG_printf("BLE attr read for handle %d\n", attr->handle);

    if (!mp_bluetooth_is_active()) {
        return BT_GATT_ERR(BT_ATT_ERR_UNLIKELY);
    }

    if (offset == 0) {
        // Allow Python code to override (by using gatts_write), or deny the read.
        // Not for the following parts of a long read, the value must not change in between.
        mp_int_t err = mp_bluetooth_gatts_on_read_request(bt_conn_index(conn), attr->handle);
        if (err) {
            return BT_GATT_ERR(err);
        }
        if (!mp_bluetooth_is_active()) {
            // Deactivated while waiting for the handler.
            return BT_GATT_ERR(BT_ATT_ERR_UNLIKELY);
        }
    }

    mp_bluetooth_gatts_db_entry_t *entry = mp_bluetooth_gatts_db_lookup(MP_STATE_PORT(bluetooth_zephyr_root_pointers)->gatts_db, attr->handle);
    if (!entry) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_HANDLE);
    }

    return bt_gatt_attr_read(conn, attr, buf, len, offset, entry->data, entry->data_len);
}

static ssize_t mp_bt_zephyr_gatts_attr_write(struct bt_conn *conn, const struct bt_gatt_attr *attr, const void *buf, uint16_t len, uint16_t offset, uint8_t flags) {
    DEBUG_printf("BLE attr write for handle %d\n", attr->handle);

    if (!mp_bluetooth_is_active()) {
        return BT_GATT_ERR(BT_ATT_ERR_UNLIKELY);
    }

    mp_bluetooth_gatts_db_entry_t *entry = mp_bluetooth_gatts_db_lookup(MP_STATE_PORT(bluetooth_zephyr_root_pointers)->gatts_db, attr->handle);
    if (!entry) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_HANDLE);
    }

    // Don't write anything if prepare flag is set
    if (flags & BT_GATT_WRITE_FLAG_PREPARE) {
        return 0;
    }

    if (offset > entry->data_alloc) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
    }

    if ((offset + len) > entry->data_alloc) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
    }

    if (entry->append) {
        offset = entry->data_len;
    }

    // copy the data into the buffer in the gatts database
    memcpy(&entry->data[offset], buf, len);
    entry->data_len = offset + len;

    mp_bluetooth_gatts_on_write(bt_conn_index(conn), attr->handle);

    return len;
}

static struct bt_gatt_attr *mp_bt_zephyr_find_attr_by_handle(uint16_t value_handle) {
    for (int i = 0; i < MP_STATE_PORT(bluetooth_zephyr_root_pointers)->n_services; i++) {
        int j = 0;
        while (MP_STATE_PORT(bluetooth_zephyr_root_pointers)->services[i]->attrs[j].uuid != NULL) {
            if (MP_STATE_PORT(bluetooth_zephyr_root_pointers)->services[i]->attrs[j].handle == value_handle) {
                return &MP_STATE_PORT(bluetooth_zephyr_root_pointers)->services[i]->attrs[j];
            }
            j++;
        }
    }
    return NULL;
}

int mp_bluetooth_gatts_notify_indicate(uint16_t conn_handle, uint16_t value_handle, int gatts_op, const uint8_t *value, size_t value_len) {
    if (!mp_bluetooth_is_active()) {
        return ERRNO_BLUETOOTH_NOT_ACTIVE;
    }

    if (value == NULL) {
        // No value given: send the value of the local database.
        int err = mp_bluetooth_gatts_read(value_handle, &value, &value_len);
        if (err) {
            return err;
        }
    }

    int err = MP_ENOENT;
    mp_bt_zephyr_conn_t *connection = mp_bt_zephyr_find_connection(conn_handle);

    if (connection) {
        struct bt_gatt_attr *attr_val = mp_bt_zephyr_find_attr_by_handle(value_handle);

        // The handle may be a handle of the remote device: The other stacks send a
        // notification for any handle, so do the same.
        struct bt_gatt_attr attr_remote = {
            .uuid = BT_UUID_DECLARE_16(0),
            .handle = value_handle,
        };
        if (gatts_op == MP_BLUETOOTH_GATTS_OP_NOTIFY
            && (attr_val == NULL || bt_uuid_cmp(attr_val->uuid, BT_UUID_GATT_CHRC) == 0)) {
            attr_val = &attr_remote;
        }

        if (attr_val) {
            switch (gatts_op) {
                case MP_BLUETOOTH_GATTS_OP_NOTIFY: {
                    err = bt_err_to_errno(bt_gatt_notify(connection->conn, attr_val, value, value_len));
                    break;
                }
                case MP_BLUETOOTH_GATTS_OP_INDICATE: {
                    err = mp_bt_zephyr_gatt_indicate(connection->conn, attr_val, value, value_len);
                    break;
                }
            }
        }
    }

    return err;
}

int mp_bluetooth_gatts_set_buffer(uint16_t value_handle, size_t len, bool append) {
    if (!mp_bluetooth_is_active()) {
        return ERRNO_BLUETOOTH_NOT_ACTIVE;
    }
    return mp_bluetooth_gatts_db_resize(MP_STATE_PORT(bluetooth_zephyr_root_pointers)->gatts_db, value_handle, len, append);
}

int mp_bluetooth_get_preferred_mtu(void) {
    if (!mp_bluetooth_is_active()) {
        mp_raise_OSError(ERRNO_BLUETOOTH_NOT_ACTIVE);
    }
    mp_raise_OSError(MP_EOPNOTSUPP);
}

int mp_bluetooth_set_preferred_mtu(uint16_t mtu) {
    if (!mp_bluetooth_is_active()) {
        return ERRNO_BLUETOOTH_NOT_ACTIVE;
    }
    return MP_EOPNOTSUPP;
}

#if MICROPY_PY_BLUETOOTH_ENABLE_CENTRAL_MODE

int mp_bluetooth_gap_scan_start(int32_t duration_ms, int32_t interval_us, int32_t window_us, bool active_scan) {
    // Stop any ongoing GAP scan.
    int ret = mp_bluetooth_gap_scan_stop();
    if (ret) {
        return ret;
    }

    struct bt_le_scan_param param = {
        .type = active_scan ? BT_HCI_LE_SCAN_ACTIVE : BT_HCI_LE_SCAN_PASSIVE,
        .options = BT_LE_SCAN_OPT_NONE,
        .interval = MAX(BLE_HCI_SCAN_ITVL_MIN, MIN(BLE_HCI_SCAN_ITVL_MAX, interval_us / 625)),
        .window = MAX(BLE_HCI_SCAN_WINDOW_MIN, MIN(BLE_HCI_SCAN_WINDOW_MAX, window_us / 625)),
    };
    k_timer_start(&mp_bluetooth_zephyr_gap_scan_timer, K_MSEC(duration_ms), K_NO_WAIT);
    mp_bluetooth_zephyr_gap_scan_state = MP_BLUETOOTH_ZEPHYR_GAP_SCAN_STATE_ACTIVE;
    int err = bt_le_scan_start(&param, NULL);
    return bt_err_to_errno(err);
}

int mp_bluetooth_gap_scan_stop(void) {
    DEBUG_printf("mp_bluetooth_gap_scan_stop\n");
    if (!mp_bluetooth_is_active()) {
        return ERRNO_BLUETOOTH_NOT_ACTIVE;
    }
    if (mp_bluetooth_zephyr_gap_scan_state == MP_BLUETOOTH_ZEPHYR_GAP_SCAN_STATE_INACTIVE) {
        // Already stopped.
        return 0;
    }
    mp_bluetooth_zephyr_gap_scan_state = MP_BLUETOOTH_ZEPHYR_GAP_SCAN_STATE_INACTIVE;
    k_timer_stop(&mp_bluetooth_zephyr_gap_scan_timer);
    int err = bt_le_scan_stop();
    if (err == 0) {
        mp_bluetooth_gap_on_scan_complete();
        return 0;
    }
    return bt_err_to_errno(err);
}

int mp_bluetooth_gap_peripheral_connect(uint8_t addr_type, const uint8_t *addr, int32_t duration_ms, int32_t min_conn_interval_us, int32_t max_conn_interval_us) {
    DEBUG_printf("mp_bluetooth_gap_peripheral_connect\n");
    if (!mp_bluetooth_is_active()) {
        return ERRNO_BLUETOOTH_NOT_ACTIVE;
    }
    mp_bluetooth_zephyr_root_pointers_t *root = MP_STATE_PORT(bluetooth_zephyr_root_pointers);
    if (root->connecting != NULL) {
        return MP_EALREADY;
    }

    // Zephyr can't scan and connect at the same time.
    int err = mp_bluetooth_gap_scan_stop();
    if (err) {
        return err;
    }

    mp_bt_zephyr_connecting_addr.type = addr_type;
    for (int i = 0; i < 6; ++i) {
        mp_bt_zephyr_connecting_addr.a.val[i] = addr[5 - i];
    }

    // Scan continuously, same parameters as NimBLE.
    struct bt_conn_le_create_param create_param = BT_CONN_LE_CREATE_PARAM_INIT(
        BT_CONN_LE_OPT_NONE, 0x0010, 0x0010);
    // In units of 10ms.
    create_param.timeout = MAX(1, MIN(UINT16_MAX, duration_ms / 10));

    struct bt_le_conn_param conn_param = BT_LE_CONN_PARAM_INIT(
        min_conn_interval_us ? min_conn_interval_us / MP_BLUETOOTH_ZEPHYR_CONN_ITVL_US : BT_GAP_INIT_CONN_INT_MIN,
        max_conn_interval_us ? max_conn_interval_us / MP_BLUETOOTH_ZEPHYR_CONN_ITVL_US : BT_GAP_INIT_CONN_INT_MAX,
        0, BT_GAP_MS_TO_CONN_TIMEOUT(4000));

    // Pre-allocate the connection structure, this is not possible in the connection callback.
    root->connecting = m_new0(mp_bt_zephyr_conn_t, 1);

    struct bt_conn *conn = NULL;
    err = bt_conn_le_create(&mp_bt_zephyr_connecting_addr, &create_param, &conn_param, &conn);
    if (err) {
        root->connecting = NULL;
        return bt_err_to_errno(err);
    }
    // Zephyr holds a reference while connecting, and mp_bt_zephyr_connected() takes one.
    bt_conn_unref(conn);
    return 0;
}

int mp_bluetooth_gap_peripheral_connect_cancel(void) {
    DEBUG_printf("mp_bluetooth_gap_peripheral_connect_cancel\n");
    if (!mp_bluetooth_is_active()) {
        return ERRNO_BLUETOOTH_NOT_ACTIVE;
    }
    if (MP_STATE_PORT(bluetooth_zephyr_root_pointers)->connecting == NULL) {
        return MP_EALREADY;
    }
    int err = MP_EALREADY;
    struct bt_conn *conn = bt_conn_lookup_addr_le(BT_ID_DEFAULT, &mp_bt_zephyr_connecting_addr);
    if (conn != NULL) {
        struct bt_conn_info info;
        if (bt_conn_get_info(conn, &info) == 0 && info.state == BT_CONN_STATE_CONNECTING) {
            err = bt_err_to_errno(bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN));
        }
        bt_conn_unref(conn);
    }
    return err;
}

#endif // MICROPY_PY_BLUETOOTH_ENABLE_CENTRAL_MODE

#if MICROPY_PY_BLUETOOTH_ENABLE_GATT_CLIENT

// Zephyr accesses the parameters until the operation completed, and the callbacks run
// in the Bluetooth thread which must not allocate: So these structures are static.
typedef struct _mp_bt_zephyr_gattc_op_t {
    atomic_t in_use;
    union {
        struct bt_gatt_discover_params discover;
        struct bt_gatt_read_params read;
        struct bt_gatt_write_params write;
    } params;
    union {
        struct {
            uint8_t event_done;
            union uuid_u uuid;
            // The end handle of a characteristic is only known when the next one is
            // found, so the last characteristic found is pending.
            bool has_filter;
            bool pending;
            uint8_t pending_properties;
            uint16_t pending_value_handle;
            uint16_t end_handle;
            mp_obj_bluetooth_uuid_t pending_uuid;
        } discover;
        uint8_t value[CONFIG_BT_L2CAP_TX_MTU];
    };
} mp_bt_zephyr_gattc_op_t;

static mp_bt_zephyr_gattc_op_t mp_bt_zephyr_gattc_ops[MP_BLUETOOTH_ZEPHYR_MAX_GATTC_OPS];

static int gattc_op_begin(uint16_t conn_handle, struct bt_conn **conn, mp_bt_zephyr_gattc_op_t **op) {
    if (!mp_bluetooth_is_active()) {
        return ERRNO_BLUETOOTH_NOT_ACTIVE;
    }
    mp_bt_zephyr_conn_t *connection = mp_bt_zephyr_find_connection(conn_handle);
    if (connection == NULL) {
        return MP_ENOTCONN;
    }
    *conn = connection->conn;
    for (size_t i = 0; i < MP_BLUETOOTH_ZEPHYR_MAX_GATTC_OPS; ++i) {
        if (atomic_cas(&mp_bt_zephyr_gattc_ops[i].in_use, 0, 1)) {
            *op = &mp_bt_zephyr_gattc_ops[i];
            memset(&(*op)->params, 0, sizeof((*op)->params));
            memset(&(*op)->discover, 0, sizeof((*op)->discover));
            return 0;
        }
    }
    return MP_EBUSY;
}

static void gattc_op_end(mp_bt_zephyr_gattc_op_t *op) {
    atomic_set(&op->in_use, 0);
}

// The operation failed to start if err is set.
static int gattc_op_started(mp_bt_zephyr_gattc_op_t *op, int err) {
    if (err) {
        gattc_op_end(op);
    }
    return bt_err_to_errno(err);
}

static mp_obj_bluetooth_uuid_t create_mp_uuid(const struct bt_uuid *uuid) {
    mp_obj_bluetooth_uuid_t result;
    result.base.type = &mp_type_bluetooth_uuid;
    switch (uuid->type) {
        case BT_UUID_TYPE_16:
            result.type = MP_BLUETOOTH_UUID_TYPE_16;
            sys_put_le16(BT_UUID_16(uuid)->val, result.data);
            break;
        case BT_UUID_TYPE_32:
            result.type = MP_BLUETOOTH_UUID_TYPE_32;
            sys_put_le32(BT_UUID_32(uuid)->val, result.data);
            break;
        default:
            result.type = MP_BLUETOOTH_UUID_TYPE_128;
            memcpy(result.data, BT_UUID_128(uuid)->val, 16);
            break;
    }
    return result;
}

// Zephyr calls bt_gatt_notification() for every notification and indication received, but only
// passes those of subscribed characteristics to the application.  modbluetooth reports all of
// them, the application itself writes the CCC descriptor.  There is no public API for this, so
// the function is wrapped by the linker, see CMakeLists.txt.
void __real_bt_gatt_notification(struct bt_conn *conn, uint16_t handle, const void *data, uint16_t length);
void __wrap_bt_gatt_notification(struct bt_conn *conn, uint16_t handle, const void *data, uint16_t length);

void __wrap_bt_gatt_notification(struct bt_conn *conn, uint16_t handle, const void *data, uint16_t length) {
    if (mp_bluetooth_is_active()) {
        // The data points into the received packet: opcode (1 byte), handle (2 bytes), data.
        const uint8_t *data_ptr = data;
        bool indicate = data_ptr[-3] == MP_BLUETOOTH_ZEPHYR_ATT_OP_INDICATE;
        mp_bluetooth_gattc_on_data_available(indicate ? MP_BLUETOOTH_IRQ_GATTC_INDICATE : MP_BLUETOOTH_IRQ_GATTC_NOTIFY,
            bt_conn_index(conn), handle, &data_ptr, &length, 1);
    }
    __real_bt_gatt_notification(conn, handle, data, length);
}

static uint8_t gattc_discover_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr, struct bt_gatt_discover_params *params) {
    mp_bt_zephyr_gattc_op_t *op = CONTAINER_OF(params, mp_bt_zephyr_gattc_op_t, params.discover);
    uint16_t conn_handle = bt_conn_index(conn);
    uint8_t event_done = op->discover.event_done;
    bool active = mp_bluetooth_is_active();

    if (op->discover.pending) {
        // The end handle is either the end of the query range (there are no more results),
        // or one before the declaration of the next characteristic.
        op->discover.pending = false;
        if (active) {
            mp_bluetooth_gattc_on_characteristic_result(conn_handle, op->discover.pending_value_handle,
                attr ? attr->handle - 1 : op->discover.end_handle, op->discover.pending_properties, &op->discover.pending_uuid);
        }
    }

    if (attr == NULL || !active) {
        // Free it first, the IRQ handler may start the next operation.
        gattc_op_end(op);
        if (active) {
            // Zephyr doesn't report errors.
            mp_bluetooth_gattc_on_discover_complete(event_done, conn_handle, 0);
        }
        return BT_GATT_ITER_STOP;
    }

    if (event_done == MP_BLUETOOTH_IRQ_GATTC_SERVICE_DONE) {
        const struct bt_gatt_service_val *service = attr->user_data;
        mp_obj_bluetooth_uuid_t uuid = create_mp_uuid(service->uuid);
        mp_bluetooth_gattc_on_primary_service_result(conn_handle, attr->handle, service->end_handle, &uuid);
    } else if (event_done == MP_BLUETOOTH_IRQ_GATTC_CHARACTERISTIC_DONE) {
        const struct bt_gatt_chrc *chrc = attr->user_data;
        if (!op->discover.has_filter || bt_uuid_cmp(chrc->uuid, &op->discover.uuid.uuid) == 0) {
            op->discover.pending = true;
            op->discover.pending_value_handle = chrc->value_handle;
            op->discover.pending_properties = chrc->properties;
            op->discover.pending_uuid = create_mp_uuid(chrc->uuid);
        }
    } else {
        mp_obj_bluetooth_uuid_t uuid = create_mp_uuid(attr->uuid);
        mp_bluetooth_gattc_on_descriptor_result(conn_handle, attr->handle, &uuid);
    }
    return BT_GATT_ITER_CONTINUE;
}

static int gattc_discover(uint16_t conn_handle, uint8_t type, uint8_t event_done, uint16_t start_handle, uint16_t end_handle, const mp_obj_bluetooth_uuid_t *uuid) {
    if (start_handle == 0 || start_handle > end_handle) {
        return MP_EINVAL;
    }
    struct bt_conn *conn;
    mp_bt_zephyr_gattc_op_t *op;
    int err = gattc_op_begin(conn_handle, &conn, &op);
    if (err) {
        return err;
    }
    op->discover.event_done = event_done;
    op->discover.end_handle = end_handle;
    op->params.discover.func = gattc_discover_cb;
    op->params.discover.type = type;
    op->params.discover.start_handle = start_handle;
    op->params.discover.end_handle = end_handle;
    if (uuid != NULL) {
        bt_uuid_create(&op->discover.uuid.uuid, uuid->data, uuid->type);
        op->discover.has_filter = true;
        if (type == BT_GATT_DISCOVER_PRIMARY) {
            op->params.discover.uuid = &op->discover.uuid.uuid;
        }
        // Characteristics are filtered by the callback: All of them are needed to find the end handles.
    }
    return gattc_op_started(op, bt_gatt_discover(conn, &op->params.discover));
}

int mp_bluetooth_gattc_discover_primary_services(uint16_t conn_handle, const mp_obj_bluetooth_uuid_t *uuid) {
    return gattc_discover(conn_handle, BT_GATT_DISCOVER_PRIMARY, MP_BLUETOOTH_IRQ_GATTC_SERVICE_DONE,
        BT_ATT_FIRST_ATTRIBUTE_HANDLE, BT_ATT_LAST_ATTRIBUTE_HANDLE, uuid);
}

int mp_bluetooth_gattc_discover_characteristics(uint16_t conn_handle, uint16_t start_handle, uint16_t end_handle, const mp_obj_bluetooth_uuid_t *uuid) {
    return gattc_discover(conn_handle, BT_GATT_DISCOVER_CHARACTERISTIC, MP_BLUETOOTH_IRQ_GATTC_CHARACTERISTIC_DONE,
        start_handle, end_handle, uuid);
}

int mp_bluetooth_gattc_discover_descriptors(uint16_t conn_handle, uint16_t start_handle, uint16_t end_handle) {
    // Same as NimBLE: start_handle is the handle of the value, the descriptors follow it.
    if (start_handle >= end_handle) {
        return MP_EINVAL;
    }
    return gattc_discover(conn_handle, BT_GATT_DISCOVER_ATTRIBUTE, MP_BLUETOOTH_IRQ_GATTC_DESCRIPTOR_DONE,
        start_handle + 1, end_handle, NULL);
}

static uint8_t gattc_read_cb(struct bt_conn *conn, uint8_t err, struct bt_gatt_read_params *params, const void *data, uint16_t length) {
    uint16_t conn_handle = bt_conn_index(conn);
    uint16_t value_handle = params->single.handle;
    gattc_op_end(CONTAINER_OF(params, mp_bt_zephyr_gattc_op_t, params.read));
    if (mp_bluetooth_is_active()) {
        if (!err) {
            const uint8_t *data_ptr = data;
            mp_bluetooth_gattc_on_data_available(MP_BLUETOOTH_IRQ_GATTC_READ_RESULT, conn_handle, value_handle, &data_ptr, &length, 1);
        }
        mp_bluetooth_gattc_on_read_write_status(MP_BLUETOOTH_IRQ_GATTC_READ_DONE, conn_handle, value_handle, err);
    }
    // Same as the other stacks: Don't read the remaining data of a long value.
    return BT_GATT_ITER_STOP;
}

int mp_bluetooth_gattc_read(uint16_t conn_handle, uint16_t value_handle) {
    struct bt_conn *conn;
    mp_bt_zephyr_gattc_op_t *op;
    int err = gattc_op_begin(conn_handle, &conn, &op);
    if (err) {
        return err;
    }
    op->params.read.func = gattc_read_cb;
    op->params.read.handle_count = 1;
    op->params.read.single.handle = value_handle;
    return gattc_op_started(op, bt_gatt_read(conn, &op->params.read));
}

static void gattc_write_cb(struct bt_conn *conn, uint8_t err, struct bt_gatt_write_params *params) {
    uint16_t value_handle = params->handle;
    gattc_op_end(CONTAINER_OF(params, mp_bt_zephyr_gattc_op_t, params.write));
    if (mp_bluetooth_is_active()) {
        mp_bluetooth_gattc_on_read_write_status(MP_BLUETOOTH_IRQ_GATTC_WRITE_DONE, bt_conn_index(conn), value_handle, err);
    }
}

int mp_bluetooth_gattc_write(uint16_t conn_handle, uint16_t value_handle, const uint8_t *value, size_t value_len, unsigned int mode) {
    if (value_handle == 0 || mode > MP_BLUETOOTH_WRITE_MODE_WITH_RESPONSE) {
        return MP_EINVAL;
    }
    struct bt_conn *conn;
    mp_bt_zephyr_gattc_op_t *op;
    int err = gattc_op_begin(conn_handle, &conn, &op);
    if (err) {
        return err;
    }

    // Same as the other stacks: Truncate the value to what fits into one packet.
    value_len = MIN(value_len, bt_gatt_get_mtu(conn) - 3);

    if (mode == MP_BLUETOOTH_WRITE_MODE_NO_RESPONSE) {
        // Zephyr copies the data.
        gattc_op_end(op);
        return bt_err_to_errno(bt_gatt_write_without_response(conn, value_handle, value, value_len, false));
    }

    value_len = MIN(value_len, sizeof(op->value));
    memcpy(op->value, value, value_len);
    op->params.write.func = gattc_write_cb;
    op->params.write.handle = value_handle;
    op->params.write.data = op->value;
    op->params.write.length = value_len;
    return gattc_op_started(op, bt_gatt_write(conn, &op->params.write));
}

static void gattc_exchange_mtu_cb(struct bt_conn *conn, uint8_t err, struct bt_gatt_exchange_params *params) {
    // The new MTU is reported by mp_bt_zephyr_att_mtu_updated().
}

int mp_bluetooth_gattc_exchange_mtu(uint16_t conn_handle) {
    static struct bt_gatt_exchange_params params = {
        .func = gattc_exchange_mtu_cb,
    };
    if (!mp_bluetooth_is_active()) {
        return ERRNO_BLUETOOTH_NOT_ACTIVE;
    }
    mp_bt_zephyr_conn_t *connection = mp_bt_zephyr_find_connection(conn_handle);
    if (connection == NULL) {
        return MP_ENOTCONN;
    }
    return bt_err_to_errno(bt_gatt_exchange_mtu(connection->conn, &params));
}

#endif // MICROPY_PY_BLUETOOTH_ENABLE_GATT_CLIENT

// Note: modbluetooth UUIDs store their data in LE.
static struct bt_uuid *create_zephyr_uuid(const mp_obj_bluetooth_uuid_t *uuid) {
    struct bt_uuid *result = (struct bt_uuid *)m_new(union uuid_u, 1);
    mp_obj_list_append(MP_STATE_PORT(bluetooth_zephyr_root_pointers)->objs_list, MP_OBJ_FROM_PTR(result));
    if (uuid->type == MP_BLUETOOTH_UUID_TYPE_16) {
        bt_uuid_create(result, uuid->data, 2);
    } else if (uuid->type == MP_BLUETOOTH_UUID_TYPE_32) {
        bt_uuid_create(result, uuid->data, 4);
    } else {    //  MP_BLUETOOTH_UUID_TYPE_128
        bt_uuid_create(result, uuid->data, 16);
    }
    return result;
}

static void gatt_db_add(const struct bt_gatt_attr *pattern, struct bt_gatt_attr *attr, size_t user_data_len) {
    const union uuid_u *u = CONTAINER_OF(pattern->uuid, union uuid_u, uuid);
    size_t uuid_size = sizeof(u->u16);

    if (u->uuid.type == BT_UUID_TYPE_32) {
        uuid_size = sizeof(u->u32);
    } else if (u->uuid.type == BT_UUID_TYPE_128) {
        uuid_size = sizeof(u->u128);
    }

    memcpy(attr, pattern, sizeof(*attr));

    // Store the UUID.
    attr->uuid = (const struct bt_uuid *)m_new(union uuid_u, 1);
    mp_obj_list_append(MP_STATE_PORT(bluetooth_zephyr_root_pointers)->objs_list, MP_OBJ_FROM_PTR(attr->uuid));
    memcpy((void *)attr->uuid, &u->uuid, uuid_size);

    // Copy user_data to the buffer.
    if (user_data_len) {
        attr->user_data = m_new(uint8_t, user_data_len);
        mp_obj_list_append(MP_STATE_PORT(bluetooth_zephyr_root_pointers)->objs_list, MP_OBJ_FROM_PTR(attr->user_data));
        memcpy(attr->user_data, pattern->user_data, user_data_len);
    }
}

static void add_service(const struct bt_uuid *u, struct bt_gatt_attr *attr) {
    union uuid_u *uuid = (union uuid_u *)u;

    size_t uuid_size = sizeof(uuid->u16);

    if (uuid->uuid.type == BT_UUID_TYPE_32) {
        uuid_size = sizeof(uuid->u32);
    } else if (uuid->uuid.type == BT_UUID_TYPE_128) {
        uuid_size = sizeof(uuid->u128);
    }

    gatt_db_add(&(struct bt_gatt_attr)BT_GATT_PRIMARY_SERVICE(&uuid->uuid), attr, uuid_size);
}

static void add_characteristic(struct add_characteristic *ch, struct bt_gatt_attr *attr_chrc, struct bt_gatt_attr *attr_value) {
    struct bt_gatt_chrc *chrc_data;

    // Add Characteristic Declaration
    gatt_db_add(&(struct bt_gatt_attr)
        BT_GATT_ATTRIBUTE(BT_UUID_GATT_CHRC,
            BT_GATT_PERM_READ,
            bt_gatt_attr_read_chrc, NULL,
            (&(struct bt_gatt_chrc) {})), attr_chrc, sizeof(*chrc_data));

    // Allow prepare writes
    ch->permissions |= BT_GATT_PERM_PREPARE_WRITE;

    // Add Characteristic Value
    gatt_db_add(&(struct bt_gatt_attr)
        BT_GATT_ATTRIBUTE(ch->uuid,
            ch->permissions & GATT_PERM_MASK,
            mp_bt_zephyr_gatts_attr_read, mp_bt_zephyr_gatts_attr_write, NULL), attr_value, 0);

    chrc_data = attr_chrc->user_data;
    chrc_data->properties = ch->properties;
    chrc_data->uuid = attr_value->uuid;
}

static void ccc_cfg_changed(const struct bt_gatt_attr *attr, uint16_t value) {
    mp_bluetooth_gatts_db_entry_t *entry = mp_bluetooth_gatts_db_lookup(MP_STATE_PORT(bluetooth_zephyr_root_pointers)->gatts_db, attr->handle);
    if (entry) {
        entry->data[0] = value;
    }
}

static struct bt_gatt_attr ccc_definition = BT_GATT_CCC(ccc_cfg_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE);

static void add_ccc(struct bt_gatt_attr *attr, struct bt_gatt_attr *attr_desc) {
    struct bt_gatt_chrc *chrc = attr->user_data;

    // Check characteristic properties
    if (!(chrc->properties & (BT_GATT_CHRC_NOTIFY | BT_GATT_CHRC_INDICATE))) {
        mp_raise_OSError(MP_EINVAL);
    }

    // Add CCC descriptor to GATT database
    gatt_db_add(&ccc_definition, attr_desc, 0);
}

static void add_cep(const struct bt_gatt_attr *attr_chrc, struct bt_gatt_attr *attr_desc) {
    struct bt_gatt_chrc *chrc = attr_chrc->user_data;
    struct bt_gatt_cep cep_value;

    // Extended Properties bit shall be set
    if (!(chrc->properties & BT_GATT_CHRC_EXT_PROP)) {
        mp_raise_OSError(MP_EINVAL);
    }

    cep_value.properties = 0x0000;

    // Add CEP descriptor to GATT database
    gatt_db_add(&(struct bt_gatt_attr)BT_GATT_CEP(&cep_value), attr_desc, sizeof(cep_value));
}

static void add_descriptor(struct bt_gatt_attr *chrc, struct add_descriptor *d, struct bt_gatt_attr *attr_desc) {
    if (!bt_uuid_cmp(d->uuid, BT_UUID_GATT_CEP)) {
        add_cep(chrc, attr_desc);
    } else if (!bt_uuid_cmp(d->uuid, BT_UUID_GATT_CCC)) {
        add_ccc(chrc, attr_desc);
    } else {
        // Allow prepare writes
        d->permissions |= BT_GATT_PERM_PREPARE_WRITE;

        gatt_db_add(&(struct bt_gatt_attr)
            BT_GATT_DESCRIPTOR(d->uuid,
                d->permissions & GATT_PERM_MASK,
                mp_bt_zephyr_gatts_attr_read, mp_bt_zephyr_gatts_attr_write, NULL), attr_desc, 0);
    }
}

MP_REGISTER_ROOT_POINTER(struct _mp_bluetooth_zephyr_root_pointers_t *bluetooth_zephyr_root_pointers);

#endif // MICROPY_PY_BLUETOOTH
