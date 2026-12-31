include(boards/mpconfigboard_esp32p4_common.cmake)

list(APPEND SDKCONFIG_DEFAULTS
    boards/sdkconfig.p4_wifi_common
    boards/WAVESHARE_ESP32_P4_WIFI6_DB/sdkconfig.board
)
