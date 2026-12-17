/*
 * This file is part of the MicroPython project, http://micropython.org/
 *
 * The MIT License (MIT)
 *
 * Copyright (c) 2017 "Eric Poulsen" <eric@zyxod.com>
 * Copyright (c) 2021 "Tobias Eydam" <tobiaseydam@hotmail.com>
 *
 * Based on the ESP IDF example code which is Public Domain / CC0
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

#if MICROPY_PY_NETWORK_LAN

#include "esp_eth.h"
#include "esp_eth_mac.h"
#include "esp_idf_version.h"
#include "esp_mac.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#if CONFIG_ETH_USE_SPI_ETHERNET
#include "driver/spi_master.h"
#endif

#include "modnetwork.h"
#include "extmod/modnetwork.h"

#ifndef NO_QSTR
#include "mdns.h"
#endif

#if MICROPY_HW_ENABLE_MDNS_QUERIES || MICROPY_HW_ENABLE_MDNS_RESPONDER
#if MICROPY_PY_NETWORK_WLAN
extern bool mdns_initialised; // Defined in network_wlan.c
#else
static bool mdns_initialised = false;
#endif
#endif

#if PHY_LAN867X_ENABLED
#include "esp_eth_phy_lan867x.h"
#endif

#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6, 0, 0)
// IDF v6 moved the internal-MAC PHY drivers out of esp_eth into component
// registry packages (see main/idf_component.yml). On v5 these headers do not
// exist separately -- esp_eth_phy.h (via esp_eth.h above) declares them all.
#if PHY_LAN87XX_ENABLED
#include "esp_eth_phy_lan87xx.h"
#endif
#if PHY_IP101_ENABLED
#include "esp_eth_phy_ip101.h"
#endif
#if PHY_RTL8201_ENABLED
#include "esp_eth_phy_rtl8201.h"
#endif
#if PHY_DP83848_ENABLED
#include "esp_eth_phy_dp83848.h"
#endif
#if PHY_KSZ80XX_ENABLED
#include "esp_eth_phy_ksz80xx.h"
#endif
#endif

// Default network.LAN() arguments, where -1 means no pin or the IDF default.
// MICROPY_HW_ETH_PHY_ADDR and MICROPY_HW_ETH_PHY_TYPE have no fallback.
#ifndef MICROPY_HW_ETH_MDC
#define MICROPY_HW_ETH_MDC (-1)
#endif
#ifndef MICROPY_HW_ETH_MDIO
#define MICROPY_HW_ETH_MDIO (-1)
#endif
#ifndef MICROPY_HW_ETH_RESET
#define MICROPY_HW_ETH_RESET (-1)
#endif
#ifndef MICROPY_HW_ETH_POWER
#define MICROPY_HW_ETH_POWER (-1)
#endif
#ifndef MICROPY_HW_ETH_RMII_REF_CLK_MODE
#define MICROPY_HW_ETH_RMII_REF_CLK_MODE (-1)
#endif
#ifndef MICROPY_HW_ETH_RMII_REF_CLK
#define MICROPY_HW_ETH_RMII_REF_CLK (-1)
#endif
#if CONFIG_IDF_TARGET_ESP32P4
#ifndef MICROPY_HW_ETH_RMII_CRS_DV
#define MICROPY_HW_ETH_RMII_CRS_DV (-1)
#endif
#ifndef MICROPY_HW_ETH_RMII_RXD0
#define MICROPY_HW_ETH_RMII_RXD0 (-1)
#endif
#ifndef MICROPY_HW_ETH_RMII_RXD1
#define MICROPY_HW_ETH_RMII_RXD1 (-1)
#endif
#ifndef MICROPY_HW_ETH_RMII_TX_EN
#define MICROPY_HW_ETH_RMII_TX_EN (-1)
#endif
#ifndef MICROPY_HW_ETH_RMII_TXD0
#define MICROPY_HW_ETH_RMII_TXD0 (-1)
#endif
#ifndef MICROPY_HW_ETH_RMII_TXD1
#define MICROPY_HW_ETH_RMII_TXD1 (-1)
#endif
#ifndef MICROPY_HW_ETH_RMII_CLK_IN
#define MICROPY_HW_ETH_RMII_CLK_IN (-1)
#endif
#ifndef MICROPY_HW_ETH_RMII_CLK_OUT
#define MICROPY_HW_ETH_RMII_CLK_OUT (-1)
#endif
#endif

typedef struct _lan_if_obj_t {
    base_if_obj_t base;
    bool initialized;
    int8_t mdc_pin;
    int8_t mdio_pin;
    #if CONFIG_IDF_TARGET_ESP32P4
    int8_t crs_dv_pin;
    int8_t rxd0_pin;
    int8_t rxd1_pin;
    int8_t tx_en_pin;
    int8_t txd0_pin;
    int8_t txd1_pin;
    int8_t clk_in_pin;
    int8_t clk_out_pin;
    #endif
    int8_t phy_reset_pin;
    int8_t phy_power_pin;
    int8_t phy_cs_pin;
    int8_t phy_int_pin;
    uint8_t phy_addr;
    uint8_t phy_type;
    esp_eth_phy_t *phy;
    esp_eth_handle_t eth_handle;
} lan_if_obj_t;

const mp_obj_type_t lan_if_type;
static lan_if_obj_t lan_obj = {{{&lan_if_type}, ESP_IF_ETH, NULL}, false, false};
static uint8_t eth_status = 0;

static void eth_event_handler(void *arg, esp_event_base_t event_base,
    int32_t event_id, void *event_data) {
    if (event_base == ETH_EVENT) {
        switch (event_id) {
            case ETHERNET_EVENT_CONNECTED:
                eth_status = ETH_CONNECTED;
                ESP_LOGI("ethernet", "Ethernet Link Up");
                break;
            case ETHERNET_EVENT_DISCONNECTED:
                eth_status = ETH_DISCONNECTED;
                ESP_LOGI("ethernet", "Ethernet Link Down");
                break;
            case ETHERNET_EVENT_START:
                eth_status = ETH_STARTED;
                ESP_LOGI("ethernet", "Ethernet Started");
                break;
            case ETHERNET_EVENT_STOP:
                eth_status = ETH_STOPPED;
                ESP_LOGI("ethernet", "Ethernet Stopped");
                break;
            default:
                break;
        }
    } else if (event_base == IP_EVENT) {
        switch (event_id) {
            case IP_EVENT_ETH_GOT_IP:
                eth_status = ETH_GOT_IP;
                ESP_LOGI("ethernet", "Ethernet Got IP");
                #if MICROPY_HW_ENABLE_MDNS_QUERIES || MICROPY_HW_ENABLE_MDNS_RESPONDER
                if (!mdns_initialised) {
                    mdns_init();
                    #if MICROPY_HW_ENABLE_MDNS_RESPONDER
                    mdns_hostname_set(mod_network_hostname_data);
                    mdns_instance_name_set(mod_network_hostname_data);
                    #endif
                    mdns_initialised = true;
                }
                #endif
                break;
            default:
                break;
        }
    }
}

static void set_mac_address(lan_if_obj_t *self, uint8_t *mac, size_t len) {
    if (len != 6) {
        mp_raise_ValueError(MP_ERROR_TEXT("invalid buffer length"));
    }
    if (((mac[0] & 0x01) != 0) ||
        (esp_eth_ioctl(self->eth_handle, ETH_CMD_S_MAC_ADDR, mac) != ESP_OK) ||
        (esp_netif_set_mac(self->base.netif, mac) != ESP_OK)) {
        mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("failed setting MAC address"));
    }
}

// Returns the GPIO number given by a pin argument of network.LAN(), or
// default_pin if the argument is None (not given).
static MP_NOINLINE int8_t get_pin_arg(mp_obj_t pin_in, int8_t default_pin) {
    return pin_in == mp_const_none ? default_pin : machine_pin_get_id(pin_in);
}

static mp_obj_t get_lan(size_t n_args, const mp_obj_t *pos_args, mp_map_t *kw_args) {
    lan_if_obj_t *self = &lan_obj;

    if (self->initialized) {
        return MP_OBJ_FROM_PTR(&lan_obj);
    }

    enum { ARG_id, ARG_mdc, ARG_mdio, ARG_reset, ARG_power, ARG_phy_addr, ARG_phy_type,
           ARG_spi, ARG_cs, ARG_int, ARG_ref_clk_mode, ARG_ref_clk,
           #if CONFIG_IDF_TARGET_ESP32P4
           ARG_crs_dv, ARG_rxd0, ARG_rxd1, ARG_tx_en,
           ARG_txd0, ARG_txd1, ARG_clk_in, ARG_clk_out,
           #endif
    };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_id,           MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_mdc,          MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_mdio,         MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_reset,        MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_power,        MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        #ifdef MICROPY_HW_ETH_PHY_ADDR
        { MP_QSTR_phy_addr,     MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = MICROPY_HW_ETH_PHY_ADDR} },
        #else
        { MP_QSTR_phy_addr,     MP_ARG_KW_ONLY | MP_ARG_REQUIRED | MP_ARG_INT },
        #endif
        #ifdef MICROPY_HW_ETH_PHY_TYPE
        { MP_QSTR_phy_type,     MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = MICROPY_HW_ETH_PHY_TYPE} },
        #else
        { MP_QSTR_phy_type,     MP_ARG_KW_ONLY | MP_ARG_REQUIRED | MP_ARG_INT },
        #endif
        { MP_QSTR_spi,          MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_cs,           MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_int,          MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_ref_clk_mode, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = MICROPY_HW_ETH_RMII_REF_CLK_MODE} },
        { MP_QSTR_ref_clk,      MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        #if CONFIG_IDF_TARGET_ESP32P4
        { MP_QSTR_crs_dv,       MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_rxd0,         MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_rxd1,         MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_tx_en,        MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_txd0,         MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_txd1,         MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_clk_in,       MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_clk_out,      MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        #endif
    };

    mp_arg_val_t args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all(n_args, pos_args, kw_args, MP_ARRAY_SIZE(allowed_args), allowed_args, args);

    self->base.active = false;

    if (args[ARG_id].u_obj != mp_const_none) {
        if (mp_obj_get_int(args[ARG_id].u_obj) != 0) {
            mp_raise_ValueError(MP_ERROR_TEXT("invalid LAN interface identifier"));
        }
    }

    self->mdc_pin = get_pin_arg(args[ARG_mdc].u_obj, MICROPY_HW_ETH_MDC);
    self->mdio_pin = get_pin_arg(args[ARG_mdio].u_obj, MICROPY_HW_ETH_MDIO);
    self->phy_reset_pin = get_pin_arg(args[ARG_reset].u_obj, MICROPY_HW_ETH_RESET);
    self->phy_power_pin = get_pin_arg(args[ARG_power].u_obj, MICROPY_HW_ETH_POWER);
    self->phy_cs_pin = get_pin_arg(args[ARG_cs].u_obj, -1);
    self->phy_int_pin = get_pin_arg(args[ARG_int].u_obj, -1);
    #if CONFIG_IDF_TARGET_ESP32P4
    self->crs_dv_pin = get_pin_arg(args[ARG_crs_dv].u_obj, MICROPY_HW_ETH_RMII_CRS_DV);
    self->rxd0_pin = get_pin_arg(args[ARG_rxd0].u_obj, MICROPY_HW_ETH_RMII_RXD0);
    self->rxd1_pin = get_pin_arg(args[ARG_rxd1].u_obj, MICROPY_HW_ETH_RMII_RXD1);
    self->tx_en_pin = get_pin_arg(args[ARG_tx_en].u_obj, MICROPY_HW_ETH_RMII_TX_EN);
    self->txd0_pin = get_pin_arg(args[ARG_txd0].u_obj, MICROPY_HW_ETH_RMII_TXD0);
    self->txd1_pin = get_pin_arg(args[ARG_txd1].u_obj, MICROPY_HW_ETH_RMII_TXD1);
    self->clk_in_pin = get_pin_arg(args[ARG_clk_in].u_obj, MICROPY_HW_ETH_RMII_CLK_IN);
    self->clk_out_pin = get_pin_arg(args[ARG_clk_out].u_obj, MICROPY_HW_ETH_RMII_CLK_OUT);
    #endif

    if (args[ARG_phy_addr].u_int < 0x00 || args[ARG_phy_addr].u_int > 0x1f) {
        mp_raise_ValueError(MP_ERROR_TEXT("invalid phy address"));
    }
    self->phy_addr = args[ARG_phy_addr].u_int;

    if (args[ARG_phy_type].u_int != PHY_LAN8710 &&
        args[ARG_phy_type].u_int != PHY_LAN8720 &&
        args[ARG_phy_type].u_int != PHY_IP101 &&
        args[ARG_phy_type].u_int != PHY_RTL8201 &&
        args[ARG_phy_type].u_int != PHY_KSZ8041 &&
        args[ARG_phy_type].u_int != PHY_KSZ8081 &&
        #if PHY_LAN867X_ENABLED
        args[ARG_phy_type].u_int != PHY_LAN8670 &&
        #endif
        #if PHY_GENERIC_ENABLED
        args[ARG_phy_type].u_int != PHY_GENERIC &&
        #endif
        #if CONFIG_ETH_USE_OPENETH
        args[ARG_phy_type].u_int != PHY_OPENETH &&
        #endif
        #if CONFIG_ETH_USE_SPI_ETHERNET
        #if CONFIG_ETH_SPI_ETHERNET_KSZ8851SNL
        args[ARG_phy_type].u_int != PHY_KSZ8851SNL &&
        #endif
        #if CONFIG_ETH_SPI_ETHERNET_DM9051
        args[ARG_phy_type].u_int != PHY_DM9051 &&
        #endif
        #if CONFIG_ETH_SPI_ETHERNET_W5500
        args[ARG_phy_type].u_int != PHY_W5500 &&
        #endif
        #endif
        args[ARG_phy_type].u_int != PHY_DP83848) {
        mp_raise_ValueError(MP_ERROR_TEXT("invalid phy type"));
    }

    eth_mac_config_t mac_config = ETH_MAC_DEFAULT_CONFIG();
    #if CONFIG_IDF_TARGET_ESP32 || CONFIG_IDF_TARGET_ESP32P4
    eth_esp32_emac_config_t esp32_config = ETH_ESP32_EMAC_DEFAULT_CONFIG();
    #endif

    esp_eth_mac_t *mac = NULL;

    #if CONFIG_IDF_TARGET_ESP32 || CONFIG_IDF_TARGET_ESP32P4
    // Dynamic ref_clk configuration.
    if (args[ARG_ref_clk_mode].u_int != -1) {
        // Map the GPIO_MODE constants to EMAC_CLK constants.
        esp32_config.clock_config.rmii.clock_mode =
            args[ARG_ref_clk_mode].u_int == GPIO_MODE_INPUT ? EMAC_CLK_EXT_IN : EMAC_CLK_OUT;
    }
    int8_t ref_clk_pin = get_pin_arg(args[ARG_ref_clk].u_obj, MICROPY_HW_ETH_RMII_REF_CLK);
    if (ref_clk_pin != -1) {
        esp32_config.clock_config.rmii.clock_gpio = ref_clk_pin;
    }
    #endif

    eth_phy_config_t phy_config = ETH_PHY_DEFAULT_CONFIG();
    phy_config.phy_addr = self->phy_addr;
    phy_config.reset_gpio_num = self->phy_reset_pin;
    self->phy = NULL;
    // Switch on the power before PHY is reset
    if (self->phy_power_pin >= 0) {
        mp_hal_pin_output(self->phy_power_pin);
        mp_hal_pin_write(self->phy_power_pin, 1);
        // let the power settle
        mp_hal_delay_ms(100);
    }
    #if CONFIG_ETH_USE_SPI_ETHERNET
    spi_device_interface_config_t devcfg = {
        .mode = 0,
        .clock_speed_hz = MICROPY_PY_NETWORK_LAN_SPI_CLOCK_SPEED_MZ * 1000 * 1000,
        .queue_size = 20,
        .spics_io_num = self->phy_cs_pin,
        .command_bits = 0, // Can both be set to 0, as the respective
        .address_bits = 0, // driver fills in proper default values.
    };
    #endif

    switch (args[ARG_phy_type].u_int) {
        #if CONFIG_IDF_TARGET_ESP32 || CONFIG_IDF_TARGET_ESP32P4
        #if PHY_LAN87XX_ENABLED
        case PHY_LAN8710:
        case PHY_LAN8720:
            self->phy = esp_eth_phy_new_lan87xx(&phy_config);
            break;
        #endif
        #if PHY_IP101_ENABLED
        case PHY_IP101:
            self->phy = esp_eth_phy_new_ip101(&phy_config);
            break;
        #endif
        #if PHY_RTL8201_ENABLED
        case PHY_RTL8201:
            self->phy = esp_eth_phy_new_rtl8201(&phy_config);
            break;
        #endif
        #if PHY_DP83848_ENABLED
        case PHY_DP83848:
            self->phy = esp_eth_phy_new_dp83848(&phy_config);
            break;
        #endif
        #if PHY_KSZ80XX_ENABLED
        case PHY_KSZ8041:
        case PHY_KSZ8081:
            self->phy = esp_eth_phy_new_ksz80xx(&phy_config);
            break;
        #endif
        #if PHY_LAN867X_ENABLED
        case PHY_LAN8670:
            self->phy = esp_eth_phy_new_lan867x(&phy_config);
            break;
        #endif
        #if PHY_GENERIC_ENABLED
        case PHY_GENERIC:
            self->phy = esp_eth_phy_new_generic(&phy_config);
            break;
        #endif
        #endif // CONFIG_IDF_TARGET_ESP32 || CONFIG_IDF_TARGET_ESP32P4
        #if CONFIG_ETH_USE_OPENETH
        case PHY_OPENETH:
            phy_config.autonego_timeout_ms = 100;
            mac = esp_eth_mac_new_openeth(&mac_config);
            self->phy = esp_eth_phy_new_dp83848(&phy_config);
            break;
        #endif
        #if CONFIG_ETH_USE_SPI_ETHERNET
        #if CONFIG_ETH_SPI_ETHERNET_KSZ8851SNL
        case PHY_KSZ8851SNL: {
            spi_host_device_t host = machine_hw_spi_get_host(args[ARG_spi].u_obj);
            eth_ksz8851snl_config_t chip_config = ETH_KSZ8851SNL_DEFAULT_CONFIG(host, &devcfg);
            chip_config.int_gpio_num = self->phy_int_pin;
            mac = esp_eth_mac_new_ksz8851snl(&chip_config, &mac_config);
            self->phy = esp_eth_phy_new_ksz8851snl(&phy_config);
            break;
        }
        #endif
        #if CONFIG_ETH_SPI_ETHERNET_DM9051
        case PHY_DM9051: {
            spi_host_device_t host = machine_hw_spi_get_host(args[ARG_spi].u_obj);
            eth_dm9051_config_t chip_config = ETH_DM9051_DEFAULT_CONFIG(host, &devcfg);
            chip_config.int_gpio_num = self->phy_int_pin;
            mac = esp_eth_mac_new_dm9051(&chip_config, &mac_config);
            self->phy = esp_eth_phy_new_dm9051(&phy_config);
            break;
        }
        #endif
        #if CONFIG_ETH_SPI_ETHERNET_W5500
        case PHY_W5500: {
            spi_host_device_t host = machine_hw_spi_get_host(args[ARG_spi].u_obj);
            eth_w5500_config_t chip_config = ETH_W5500_DEFAULT_CONFIG(host, &devcfg);
            chip_config.int_gpio_num = self->phy_int_pin;
            mac = esp_eth_mac_new_w5500(&chip_config, &mac_config);
            self->phy = esp_eth_phy_new_w5500(&phy_config);
            break;
        }
        #endif
        #endif
    }

    #if CONFIG_IDF_TARGET_ESP32 || CONFIG_IDF_TARGET_ESP32P4
    // SPI PHYs and the emulated OpenCores MAC (created above) don't use the
    // internal EMAC.
    bool use_internal_emac = !IS_SPI_PHY(args[ARG_phy_type].u_int);
    #if CONFIG_ETH_USE_OPENETH
    use_internal_emac = use_internal_emac && args[ARG_phy_type].u_int != PHY_OPENETH;
    #endif
    if (use_internal_emac) {
        if (self->mdc_pin == -1 || self->mdio_pin == -1) {
            mp_raise_ValueError(MP_ERROR_TEXT("mdc and mdio must be specified"));
        }
        #if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6, 0, 0)
        esp32_config.smi_gpio.mdc_num = self->mdc_pin;
        esp32_config.smi_gpio.mdio_num = self->mdio_pin;
        #else
        esp32_config.smi_mdc_gpio_num = self->mdc_pin;
        esp32_config.smi_mdio_gpio_num = self->mdio_pin;
        #endif

        #if CONFIG_IDF_TARGET_ESP32P4
        if (self->crs_dv_pin != -1) {
            esp32_config.emac_dataif_gpio.rmii.crs_dv_num = self->crs_dv_pin;
        }
        if (self->rxd0_pin != -1) {
            esp32_config.emac_dataif_gpio.rmii.rxd0_num = self->rxd0_pin;
        }
        if (self->rxd1_pin != -1) {
            esp32_config.emac_dataif_gpio.rmii.rxd1_num = self->rxd1_pin;
        }
        if (self->tx_en_pin != -1) {
            esp32_config.emac_dataif_gpio.rmii.tx_en_num = self->tx_en_pin;
        }
        if (self->txd0_pin != -1) {
            esp32_config.emac_dataif_gpio.rmii.txd0_num = self->txd0_pin;
        }
        if (self->txd1_pin != -1) {
            esp32_config.emac_dataif_gpio.rmii.txd1_num = self->txd1_pin;
        }
        if (self->clk_out_pin != -1) {
            if (self->clk_in_pin == -1) {
                mp_raise_ValueError(MP_ERROR_TEXT("clk_in must be specified if clk_out is specified"));
            }
            esp32_config.clock_config.rmii.clock_mode = EMAC_CLK_OUT;
            esp32_config.clock_config.rmii.clock_gpio = self->clk_out_pin;
            esp32_config.clock_config_out_in.rmii.clock_mode = EMAC_CLK_EXT_IN;
            esp32_config.clock_config_out_in.rmii.clock_gpio = self->clk_in_pin;
        } else if (self->clk_in_pin != -1) {
            esp32_config.clock_config.rmii.clock_mode = EMAC_CLK_EXT_IN;
            esp32_config.clock_config.rmii.clock_gpio = self->clk_in_pin;
        }
        #endif

        mac = esp_eth_mac_new_esp32(&esp32_config, &mac_config);
    }
    #endif

    if (esp_netif_init() != ESP_OK) {
        mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("esp_netif_init failed"));
    }

    esp_netif_config_t cfg = ESP_NETIF_DEFAULT_ETH();
    self->base.netif = esp_netif_new(&cfg);
    if (self->base.netif == NULL) {
        mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("esp_netif_new failed"));
    }

    nlr_buf_t nlr;
    if (nlr_push(&nlr) == 0) {
        if (esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID, &eth_event_handler, NULL) != ESP_OK) {
            mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("esp_event_handler_register failed"));
        }

        if (esp_event_handler_register(IP_EVENT, ESP_EVENT_ANY_ID, &eth_event_handler, NULL) != ESP_OK) {
            mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("esp_event_handler_register failed"));
        }

        esp_eth_config_t config = ETH_DEFAULT_CONFIG(mac, self->phy);

        esp_err_t esp_err = esp_eth_driver_install(&config, &self->eth_handle);
        if (esp_err != ESP_OK) {
            if (esp_err == ESP_ERR_INVALID_ARG) {
                mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("esp_eth_driver_install failed with invalid argument"));
            } else if (esp_err == ESP_ERR_NO_MEM) {
                mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("esp_eth_driver_install failed with no memory for driver"));
            } else {
                mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("esp_eth_driver_install failed"));
            }
        }

        if (esp_netif_attach(self->base.netif, esp_eth_new_netif_glue(self->eth_handle)) != ESP_OK) {
            mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("esp_netif_attach failed"));
        }

        // If MAC address is unset, set it to the address reserved for the ESP32 ETH interface
        uint8_t mac_addr[6];
        esp_eth_ioctl(self->eth_handle, ETH_CMD_G_MAC_ADDR, mac_addr);
        if ((mac_addr[0] | mac_addr[1] | mac_addr[2] | mac_addr[3] | mac_addr[4] | mac_addr[5]) == 0) {
            esp_read_mac(mac_addr, ESP_MAC_ETH);  // Get ESP32 MAC address for ETH iface
            set_mac_address(self, mac_addr, sizeof(mac_addr));
        }

        nlr_pop();
    } else {
        esp_netif_destroy(self->base.netif);
        nlr_jump(nlr.ret_val);
    }

    eth_status = ETH_INITIALIZED;
    self->initialized = true;

    return MP_OBJ_FROM_PTR(&lan_obj);
}
MP_DEFINE_CONST_FUN_OBJ_KW(esp_network_get_lan_obj, 0, get_lan);

static mp_obj_t lan_active(size_t n_args, const mp_obj_t *args) {
    lan_if_obj_t *self = MP_OBJ_TO_PTR(args[0]);

    if (n_args > 1) {
        bool make_active = mp_obj_is_true(args[1]);
        if (make_active && !self->base.active) {
            esp_netif_set_hostname(self->base.netif, mod_network_hostname_data);
            self->base.active = (esp_eth_start(self->eth_handle) == ESP_OK);
            if (!self->base.active) {
                mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("ethernet enable failed"));
            }
        } else if (!make_active && self->base.active) {
            self->base.active = !(esp_eth_stop(self->eth_handle) == ESP_OK);
            if (self->base.active) {
                mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("ethernet disable failed"));
            }
        }
    }

    return mp_obj_new_bool(self->base.active);
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(lan_active_obj, 1, 2, lan_active);

static mp_obj_t lan_status(mp_obj_t self_in) {
    return MP_OBJ_NEW_SMALL_INT(eth_status);
}
static MP_DEFINE_CONST_FUN_OBJ_1(lan_status_obj, lan_status);

static mp_obj_t lan_isconnected(mp_obj_t self_in) {
    lan_if_obj_t *self = MP_OBJ_TO_PTR(self_in);
    return mp_obj_new_bool(self->base.active && (eth_status == ETH_GOT_IP));
}
static MP_DEFINE_CONST_FUN_OBJ_1(lan_isconnected_obj, lan_isconnected);

static mp_obj_t lan_config(size_t n_args, const mp_obj_t *args, mp_map_t *kwargs) {
    if (n_args != 1 && kwargs->used != 0) {
        mp_raise_TypeError(MP_ERROR_TEXT("either pos or kw args are allowed"));
    }
    lan_if_obj_t *self = MP_OBJ_TO_PTR(args[0]);

    if (kwargs->used != 0) {

        for (size_t i = 0; i < kwargs->alloc; i++) {
            if (mp_map_slot_is_filled(kwargs, i)) {
                switch (mp_obj_str_get_qstr(kwargs->table[i].key)) {
                    case MP_QSTR_mac: {
                        mp_buffer_info_t bufinfo;
                        mp_get_buffer_raise(kwargs->table[i].value, &bufinfo, MP_BUFFER_READ);
                        set_mac_address(self, bufinfo.buf, bufinfo.len);
                        break;
                    }
                    default:
                        break;
                }
            }
        }
        return mp_const_none;
    }

    if (n_args != 2) {
        mp_raise_TypeError(MP_ERROR_TEXT("can query only one param"));
    }

    mp_obj_t val = mp_const_none;

    switch (mp_obj_str_get_qstr(args[1])) {
        case MP_QSTR_mac: {
            uint8_t mac[6];
            esp_eth_ioctl(self->eth_handle, ETH_CMD_G_MAC_ADDR, mac);
            return mp_obj_new_bytes(mac, sizeof(mac));
        }
        case MP_QSTR_ifname: {
            val = esp_ifname(self->base.netif);
            break;
        }
        default:
            mp_raise_ValueError(MP_ERROR_TEXT("unknown config param"));
    }

    return val;
}
static MP_DEFINE_CONST_FUN_OBJ_KW(lan_config_obj, 1, lan_config);

static const mp_rom_map_elem_t lan_if_locals_dict_table[] = {
    { MP_ROM_QSTR(MP_QSTR_active), MP_ROM_PTR(&lan_active_obj) },
    { MP_ROM_QSTR(MP_QSTR_isconnected), MP_ROM_PTR(&lan_isconnected_obj) },
    { MP_ROM_QSTR(MP_QSTR_status), MP_ROM_PTR(&lan_status_obj) },
    { MP_ROM_QSTR(MP_QSTR_config), MP_ROM_PTR(&lan_config_obj) },
    { MP_ROM_QSTR(MP_QSTR_ifconfig), MP_ROM_PTR(&esp_network_ifconfig_obj) },
    { MP_ROM_QSTR(MP_QSTR_ipconfig), MP_ROM_PTR(&esp_nic_ipconfig_obj) },
};

static MP_DEFINE_CONST_DICT(lan_if_locals_dict, lan_if_locals_dict_table);

MP_DEFINE_CONST_OBJ_TYPE(
    lan_if_type,
    MP_QSTR_LAN,
    MP_TYPE_FLAG_NONE,
    locals_dict, &lan_if_locals_dict
    );

#endif
