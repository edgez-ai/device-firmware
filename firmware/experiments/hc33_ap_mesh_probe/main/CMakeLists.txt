# SPDX-License-Identifier: Apache-2.0
get_filename_component(FIRMWARE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
# The pinned component omits its station adapter; include it only in this test.
if(HC33_MESH_PEER)
 set(PROBE_SOURCES "mesh_peer.c" "beacon_parser.c")
elseif(HC33_DUAL_BEACON_OBSERVER)
 set(PROBE_SOURCES "dual_beacon.c" "beacon_parser.c")
else()
 set(PROBE_SOURCES "main.c")
endif()
if(HC33_STA_UART)
 set(UART_REQUIREMENT esp_driver_uart)
endif()
idf_component_register(SRCS ${PROBE_SOURCES}
 INCLUDE_DIRS "." REQUIRES halow nvs_flash esp_wifi esp_event esp_netif ${UART_REQUIREMENT})

if(HC33_STA_PING AND NOT HC33_DUAL_BEACON_OBSERVER)
 target_compile_definitions(${COMPONENT_LIB} PRIVATE HC33_STA_PING=1)
endif()

if(HC33_MESH_PEER)
 if(HC33_MESH_DISCOVERY_RX)
  target_compile_definitions(${COMPONENT_LIB} PRIVATE HC33_MESH_DISCOVERY_RX=1)
 endif()
 if(HC33_MESH_PEER_CONTINUOUS)
  target_compile_definitions(${COMPONENT_LIB} PRIVATE HC33_MESH_PEER_SECONDS=0)
 endif()
 target_include_directories(${COMPONENT_LIB} PRIVATE
  "$ENV{EDGEZ_HALOW_MESH_SOURCE_ROOT}/include"
  "${CMAKE_CURRENT_LIST_DIR}/../../ap_mesh_us915/src"
  "${FIRMWARE_ROOT}/esp32/platforms/esp-halow/halow/components/edgez-rf-api/include")
 target_compile_definitions(${COMPONENT_LIB} PRIVATE EDGEZ_DIAGNOSTICS_ENABLED=1)
endif()

if(HC33_STA_UART)
 target_compile_definitions(${COMPONENT_LIB} PRIVATE HC33_STA_UART=1)
endif()

if(HC33_STA_HTTP)
 target_sources(${COMPONENT_LIB} PRIVATE http_probe.c)
 target_compile_definitions(${COMPONENT_LIB} PRIVATE HC33_STA_HTTP=1)
endif()
