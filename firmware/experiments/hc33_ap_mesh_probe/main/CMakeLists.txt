# SPDX-License-Identifier: Apache-2.0
get_filename_component(FIRMWARE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
# The pinned component omits its station adapter; include it only in this test.
if(HC33_DUAL_BEACON_OBSERVER)
 set(PROBE_SOURCES "dual_beacon.c" "beacon_parser.c")
else()
 set(PROBE_SOURCES "main.c")
endif()
idf_component_register(SRCS ${PROBE_SOURCES}
 INCLUDE_DIRS "." REQUIRES halow nvs_flash esp_wifi esp_event esp_netif)
