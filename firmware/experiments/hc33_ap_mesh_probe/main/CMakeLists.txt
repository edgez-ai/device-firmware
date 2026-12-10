# SPDX-License-Identifier: Apache-2.0
get_filename_component(FIRMWARE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
# The pinned component omits its station adapter; include it only in this test.
idf_component_register(SRCS "main.c" "udp_power.c"
 INCLUDE_DIRS "." REQUIRES halow nvs_flash esp_wifi esp_event esp_netif esp_driver_uart)
