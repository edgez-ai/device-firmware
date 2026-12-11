# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.20.0)
get_filename_component(FIRMWARE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
set(MORSE_MODULE "${FIRMWARE_ROOT}/platforms/mm-iot-zephyr")
list(APPEND ZEPHYR_EXTRA_MODULES "${MORSE_MODULE}")
set(DTC_OVERLAY_FILE "${FIRMWARE_ROOT}/zephyr/boards/edgez_nrf54l15_fgh200m_radar.overlay;${CMAKE_CURRENT_LIST_DIR}/app.overlay")
# Packaged Python generators need not carry an executable bit on macOS.
if(EXISTS "$ENV{AP_MESH_ZEPHYR_ROOT}/scripts/build/gen_kobject_list.py")
 set(GEN_KOBJECT_LIST "$ENV{AP_MESH_ZEPHYR_ROOT}/scripts/build/gen_kobject_list.py" CACHE FILEPATH "Zephyr Python object generator" FORCE)
endif()
if("$ENV{AP_MESH_SHARED_DEBUG}" STREQUAL "1")
 # Native STA and AP each allocate IPv4 interface state, even in this AP bench.
 if("$ENV{AP_MESH_BATMAN_HTTP}" STREQUAL "1")
  if("$ENV{AP_MESH_AP_RELAY}" STREQUAL "1")
   set(SHARED_IPV4_COUNT 4)
  else()
   set(SHARED_IPV4_COUNT 3)
  endif()
 else()
  set(SHARED_IPV4_COUNT 2)
 endif()
 file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/shared_ipv4.conf" "CONFIG_NET_IF_MAX_IPV4_COUNT=${SHARED_IPV4_COUNT}\n")
 list(APPEND EXTRA_CONF_FILE "${CMAKE_CURRENT_BINARY_DIR}/shared_ipv4.conf")
endif()
if("$ENV{AP_MESH_BATMAN_HTTP}" STREQUAL "1")
 list(APPEND EXTRA_CONF_FILE "${CMAKE_CURRENT_LIST_DIR}/batman_http.conf")
endif()
if("$ENV{AP_MESH_AP_RELAY}" STREQUAL "1")
 list(APPEND EXTRA_CONF_FILE "${CMAKE_CURRENT_LIST_DIR}/ap_relay.conf")
endif()
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
if("$ENV{AP_MESH_BATMAN_HTTP}" STREQUAL "1")
 target_sources(app PRIVATE ../src/batman_http.c)
 target_compile_definitions(morselib PRIVATE AP_MESH_BATMAN_HTTP=1)
 target_compile_definitions(mmpktmem PRIVATE MMPKTMEM_TX_MGMT_POOL_N_BLOCKS=2)
endif()
project(ap_mesh_us915)
set(SDK "${MORSE_MODULE}/submodules/mm-iot-sdk")
# Build a test-only source copy with an explicitly exported mmwlan* probe.
# No vendor source files or production targets are modified.
set(SHIM "${SDK}/framework/morselib/src/umac/umac_mmdrv_shim.c")
file(READ "${SHIM}" CONTENT)
file(READ "${CMAKE_CURRENT_LIST_DIR}/../src/vif_probe.inc" PROBE)
if("$ENV{AP_MESH_SHARED_DEBUG}" STREQUAL "1" OR "$ENV{AP_MESH_LIFECYCLE_CONTROL}" STREQUAL "1" OR "$ENV{AP_MESH_PREALLOCATE}" STREQUAL "1" OR "$ENV{AP_MESH_FW_CONFIG}" STREQUAL "1")
 target_compile_definitions(morselib PRIVATE AP_MESH_RX_ROUTING=1)
 target_include_directories(morselib PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src")
 string(REPLACE "void mmdrv_host_process_rx_frame(struct mmpkt *rxbuf, uint16_t channel)\n{"
   "void mmdrv_host_process_rx_frame(struct mmpkt *rxbuf, uint16_t channel)\n{\n    mmwlan_edgez_route_ap_rx(rxbuf);\n    if (mmwlan_edgez_probe_rx(rxbuf)) return;" CONTENT "${CONTENT}")
 string(PREPEND CONTENT "#include <stdbool.h>\nstruct mmpkt;\nvoid mmwlan_edgez_route_ap_rx(struct mmpkt *packet);\nbool mmwlan_edgez_probe_rx(struct mmpkt *packet);\n")
 set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/../src/shared_policy.h")
endif()
if("$ENV{AP_MESH_SHARED_DEBUG}" STREQUAL "1")
 file(READ "${CMAKE_CURRENT_LIST_DIR}/../src/shared_radio.inc" SHARED_RADIO)
 # Hook before native packet dispatch; non-Mesh ownership remains native.
 string(REPLACE "    if (mmwlan_edgez_probe_rx(rxbuf)) return;"
   "    if (mmwlan_shared_rx(rxbuf, channel)) return;\n    if (mmwlan_edgez_probe_rx(rxbuf)) return;" CONTENT "${CONTENT}")
 string(REPLACE "void mmdrv_host_process_tx_status(struct mmpkt *mmpkt)\n{"
   "void mmdrv_host_process_tx_status(struct mmpkt *mmpkt)\n{\n    if (mmwlan_shared_tx_status(mmpkt)) return;" CONTENT "${CONTENT}")
 string(REPLACE "void mmdrv_host_hw_restart_required(void)\n{"
   "void mmdrv_host_hw_restart_required(void)\n{\n    mmwlan_shared_restart();" CONTENT "${CONTENT}")
 # A debug AP cannot survive native automatic restart. Report and allow the
 # application/bench supervisor to stop Mesh and restore the known AP image.
 string(REPLACE "MMLOG_ERR(\"Unable to recover from hardware restart with AP interface active\\n\");\n        MMOSAL_ASSERT(false);"
   "MMLOG_ERR(\"Shared debug: radio restart while AP active; restore AP baseline\\n\");\n        return;" CONTENT "${CONTENT}")
 set(SHARED_INCLUDE [=[#include "shared_mesh.h"
]=])
 string(PREPEND CONTENT "${SHARED_INCLUDE}")
 string(APPEND PROBE "\n${SHARED_RADIO}")
 target_include_directories(morselib PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../src"
   "${MORSE_MODULE}/submodules/edgez-rf-api/include")
 target_sources(app PRIVATE ../src/shared_mesh.c)
 set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
   "${CMAKE_CURRENT_LIST_DIR}/../src/shared_radio.inc" "${CMAKE_CURRENT_LIST_DIR}/../src/shared_mesh.h"
   "${CMAKE_CURRENT_LIST_DIR}/../src/shared_policy.h")
endif()
if("$ENV{AP_MESH_SHARED_DEBUG}" STREQUAL "1")
 # Bounded bench: expose native port gating and Ethernet handoff decisions.
 set(DATA_SOURCE "${SDK}/framework/morselib/src/umac/datapath/umac_datapath.c")
 file(READ "${DATA_SOURCE}" DATA_CONTENT)
 set(LLC_DUMP [=[MMLOG_DUMP_INF("Unable to find matching LLC/SNAP in buffer:\n    ",
                       header,
                       sizeof(snap_802_1h));]=])
 string(FIND "${DATA_CONTENT}" "${LLC_DUMP}" LLC_OFFSET)
 if(LLC_OFFSET EQUAL -1)
  message(FATAL_ERROR "Native LLC diagnostic signature changed")
 endif()
 string(REPLACE "${LLC_DUMP}" "MMLOG_INF(\"LLC mismatch header=%02x:%02x:%02x:%02x:%02x:%02x\\n\",header[0],header[1],header[2],header[3],header[4],header[5]);" DATA_CONTENT "${DATA_CONTENT}")
 file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/ap_mesh_datapath.c" "${DATA_CONTENT}")
 get_target_property(DATA_SOURCES morselib SOURCES)
 list(REMOVE_ITEM DATA_SOURCES "${DATA_SOURCE}")
 set_property(TARGET morselib PROPERTY SOURCES "${DATA_SOURCES};${CMAKE_CURRENT_BINARY_DIR}/ap_mesh_datapath.c")
 target_include_directories(morselib PRIVATE "${SDK}/framework/morselib/src/umac/datapath")
 set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${DATA_SOURCE}")
 set_property(SOURCE "${CMAKE_CURRENT_BINARY_DIR}/ap_mesh_datapath.c"
  "${SDK}/framework/morselib/src/umac/datapath/umac_datapath_ap.c"
  "${SDK}/framework/morselib/src/umac/ap/umac_ap.c"
  TARGET_DIRECTORY morselib APPEND PROPERTY COMPILE_DEFINITIONS MMLOG_LEVEL_OVRD=6)
 set(VIF_SOURCE "${SDK}/framework/morselib/src/umac/interface/umac_interface.c")
 file(READ "${VIF_SOURCE}" VIF_CONTENT)
 string(REPLACE "MMLOG_WRN(\"Failed to get data for vif_id %u, vif %u\\n\", vif_id, vif);"
  "MMLOG_WRN(\"Invalid RX/TX VIF=%u caller=%p\\n\", vif_id, __builtin_return_address(0));" VIF_CONTENT "${VIF_CONTENT}")
 file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/ap_mesh_interface.c" "${VIF_CONTENT}")
 get_target_property(VIF_SOURCES morselib SOURCES)
 list(REMOVE_ITEM VIF_SOURCES "${VIF_SOURCE}")
 set_property(TARGET morselib PROPERTY SOURCES "${VIF_SOURCES};${CMAKE_CURRENT_BINARY_DIR}/ap_mesh_interface.c")
 target_include_directories(morselib PRIVATE "${SDK}/framework/morselib/src/umac/interface")
 set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${VIF_SOURCE}")
endif()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/ap_mesh_shim.c" "${CONTENT}\n${PROBE}")
set(COMMAND_SOURCE "${SDK}/framework/morselib/src/driver/morse_driver/command.c")
file(READ "${COMMAND_SOURCE}" COMMAND_CONTENT)
string(REPLACE "#define MM_MAX_COMMAND_RETRY 3" "#define MM_MAX_COMMAND_RETRY 3\nvolatile int mmwlan_edgez_add_if_fwret;" COMMAND_CONTENT "${COMMAND_CONTENT}")
string(REPLACE "status = (fw_ret == 0) ? MMWLAN_SUCCESS : MMWLAN_COMMAND_ERROR;" "status = (fw_ret == 0) ? MMWLAN_SUCCESS : MMWLAN_COMMAND_ERROR;\n        if (le16toh(cmd->hdr.message_id) == MORSE_CMD_ID_ADD_INTERFACE) mmwlan_edgez_add_if_fwret = fw_ret;" COMMAND_CONTENT "${COMMAND_CONTENT}")
if("$ENV{AP_MESH_FW_CONFIG}" STREQUAL "1")
 string(REPLACE "volatile int mmwlan_edgez_add_if_fwret;" "volatile int mmwlan_edgez_add_if_fwret;\nvolatile int mmwlan_edgez_mesh_fwret;" COMMAND_CONTENT "${COMMAND_CONTENT}")
 string(REPLACE "status = (fw_ret == 0) ? MMWLAN_SUCCESS : MMWLAN_COMMAND_ERROR;" "status = (fw_ret == 0) ? MMWLAN_SUCCESS : MMWLAN_COMMAND_ERROR;\n        if (le16toh(cmd->hdr.message_id) == 0x0039) mmwlan_edgez_mesh_fwret = fw_ret;" COMMAND_CONTENT "${COMMAND_CONTENT}")
endif()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/ap_mesh_command.c" "${COMMAND_CONTENT}")
get_target_property(SOURCES morselib SOURCES)
list(REMOVE_ITEM SOURCES "${SHIM}" "${COMMAND_SOURCE}")
set_property(TARGET morselib PROPERTY SOURCES "${SOURCES};${CMAKE_CURRENT_BINARY_DIR}/ap_mesh_shim.c;${CMAKE_CURRENT_BINARY_DIR}/ap_mesh_command.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${SHIM}" "${COMMAND_SOURCE}" "${CMAKE_CURRENT_LIST_DIR}/../src/vif_probe.inc")
target_include_directories(morselib PRIVATE "${SDK}/framework/morselib/src/driver/morse_driver")
if("$ENV{AP_MESH_FW_CONFIG}" STREQUAL "1")
 target_compile_definitions(morselib PRIVATE AP_MESH_FW_CONFIG=1)
 set(SKBQ_SOURCE "${SDK}/framework/morselib/src/driver/morse_driver/skbq.c")
 file(READ "${SKBQ_SOURCE}" SKBQ_CONTENT)
 file(READ "${CMAKE_CURRENT_LIST_DIR}/../src/beacon_status.inc" BEACON_STATUS)
 set(BEACON_COMPLETION "if (tx_sts && tx_sts->channel == MORSE_SKB_CHAN_BEACON)\n    {")
 string(FIND "${SKBQ_CONTENT}" "${BEACON_COMPLETION}" BEACON_STATUS_OFFSET)
 if(BEACON_STATUS_OFFSET EQUAL -1)
  message(FATAL_ERROR "Native beacon completion signature changed")
 endif()
 string(REPLACE "${BEACON_COMPLETION}" "${BEACON_COMPLETION}\n        edgez_record_beacon_status(tx_metadata->vif_id, le32toh(tx_sts->flags), tx_sts->rates[0].count);" SKBQ_CONTENT "${SKBQ_CONTENT}")
 file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/ap_mesh_skbq.c" "${BEACON_STATUS}\n${SKBQ_CONTENT}")
 get_target_property(SKBQ_SOURCES morselib SOURCES)
 list(REMOVE_ITEM SKBQ_SOURCES "${SKBQ_SOURCE}")
 set_property(TARGET morselib PROPERTY SOURCES "${SKBQ_SOURCES};${CMAKE_CURRENT_BINARY_DIR}/ap_mesh_skbq.c")
 set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${SKBQ_SOURCE}"
   "${CMAKE_CURRENT_LIST_DIR}/../src/beacon_status.inc")
endif()
foreach(TARGET_NAME mmhostap morselib mmutils)
 target_include_directories(${TARGET_NAME} PRIVATE "${FIRMWARE_ROOT}/compat")
endforeach()
target_sources(app PRIVATE ../src/main.c)
target_link_libraries(app PRIVATE libmorse_interface)
add_custom_target(radar_pio_prebuild)
add_dependencies(radar_pio_prebuild libmorse_build firmware)

# Compile the complete common Mesh core from the developer checkout, never the
# protected prebuilt archive. The RF owner remains the single native SDK driver.
set(EDGEZ_HALOW_MESH_SOURCE_ROOT "$ENV{EDGEZ_HALOW_MESH_SOURCE_ROOT}" CACHE PATH "EdgeZ Mesh source checkout" FORCE)
if(NOT EXISTS "${EDGEZ_HALOW_MESH_SOURCE_ROOT}/ports/zephyr/component.cmake")
 message(FATAL_ERROR "EdgeZ HaLow Mesh source checkout is required")
endif()
include("${EDGEZ_HALOW_MESH_SOURCE_ROOT}/ports/zephyr/component.cmake")
add_library(edgez_mesh_source STATIC ${EDGEZ_HALOW_MESH_COMMON_SOURCES})
target_include_directories(edgez_mesh_source PUBLIC "${EDGEZ_HALOW_MESH_INCLUDE_DIR}"
 "${MORSE_MODULE}/submodules/edgez-rf-api/include")
target_compile_definitions(edgez_mesh_source PUBLIC EDGEZ_DIAGNOSTICS_ENABLED=1)
target_link_libraries(edgez_mesh_source PRIVATE zephyr_interface)
target_link_libraries(app PRIVATE edgez_mesh_source)
add_dependencies(radar_pio_prebuild edgez_mesh_source)
message(STATUS "Building EdgeZ Mesh from source: ${EDGEZ_HALOW_MESH_SOURCE_ROOT}; diagnostics enabled")

# Instrument a generated driver copy, preserving the shared SDK checkout.
set(DRIVER_SOURCE "${SDK}/framework/morselib/src/driver/driver.c")
file(READ "${DRIVER_SOURCE}" DRIVER_CONTENT)
file(READ "${CMAKE_CURRENT_LIST_DIR}/../src/driver_debug.inc" DRIVER_DEBUG)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/ap_mesh_driver.c" "${DRIVER_CONTENT}\n${DRIVER_DEBUG}")
get_target_property(DRIVER_SOURCES morselib SOURCES)
list(REMOVE_ITEM DRIVER_SOURCES "${DRIVER_SOURCE}")
set_property(TARGET morselib PROPERTY SOURCES "${DRIVER_SOURCES};${CMAKE_CURRENT_BINARY_DIR}/ap_mesh_driver.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${DRIVER_SOURCE}" "${CMAKE_CURRENT_LIST_DIR}/../src/driver_debug.inc")
target_include_directories(morselib PRIVATE "${SDK}/framework/morselib/src/driver")
# DEBUG on selected interface/beacon paths; avoid per-packet/crypto dumps.
set_property(SOURCE "${CMAKE_CURRENT_BINARY_DIR}/ap_mesh_driver.c"
 "${CMAKE_CURRENT_BINARY_DIR}/ap_mesh_shim.c"
 "${CMAKE_CURRENT_BINARY_DIR}/ap_mesh_command.c"
 "${SDK}/framework/morselib/src/umac/interface/umac_interface.c"
 "${SDK}/framework/morselib/src/driver/beacon/beacon.c"
 TARGET_DIRECTORY morselib APPEND PROPERTY COMPILE_DEFINITIONS MMLOG_LEVEL_OVRD=6)

# DTIM override is isolated to the selected test profile. Keep the Zephyr AP
# wrapper, channel/security handling and shared SDK source checkout unchanged.
set(AP_MESH_DTIM_PERIOD "$ENV{AP_MESH_DTIM_PERIOD}")
if(AP_MESH_DTIM_PERIOD MATCHES "^[1-9][0-9]*$")
 set(UMAC_SOURCE "${SDK}/framework/morselib/src/umac/umac.c")
 file(READ "${UMAC_SOURCE}" UMAC_CONTENT)
 set(AP_ENABLE_SIGNATURE "enum mmwlan_status mmwlan_ap_enable(const struct mmwlan_ap_args *args)\n{")
 string(FIND "${UMAC_CONTENT}" "${AP_ENABLE_SIGNATURE}" AP_SIGNATURE_OFFSET)
 if(AP_SIGNATURE_OFFSET EQUAL -1)
  message(FATAL_ERROR "Native AP enable signature changed; DTIM override not applied")
 endif()
 string(REPLACE "${AP_ENABLE_SIGNATURE}" "${AP_ENABLE_SIGNATURE}\n    if (args == NULL) return MMWLAN_INVALID_ARGUMENT;\n    struct mmwlan_ap_args timing_args = *args;\n    timing_args.dtim_period = ${AP_MESH_DTIM_PERIOD};\n    args = &timing_args;" UMAC_CONTENT "${UMAC_CONTENT}")
 file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/ap_mesh_umac.c" "${UMAC_CONTENT}")
 get_target_property(UMAC_SOURCES morselib SOURCES)
 list(REMOVE_ITEM UMAC_SOURCES "${UMAC_SOURCE}")
 set_property(TARGET morselib PROPERTY SOURCES "${UMAC_SOURCES};${CMAKE_CURRENT_BINARY_DIR}/ap_mesh_umac.c")
 target_include_directories(morselib PRIVATE "${SDK}/framework/morselib/src/umac")
 set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${UMAC_SOURCE}")
 message(STATUS "AP-only test DTIM override: ${AP_MESH_DTIM_PERIOD}")
endif()

# The AP radio already accepts ToDS Ethernet traffic from associated clients.
# Expose software Ethernet promiscuity to Zephyr's official bridge, without
# enabling RF monitor/promiscuous mode or changing the native STA/AP lifetime.
if("$ENV{AP_MESH_AP_RELAY}" STREQUAL "1")
 set(AP_NET_SOURCE "${MORSE_MODULE}/drivers/wifi/morsemicro/net_mgmt.c")
 file(READ "${AP_NET_SOURCE}" AP_NET_CONTENT)
 set(AP_NET_ANCHOR "const struct net_wifi_mgmt_offload morsemicro_net_mgmt_ap_ops = {")
 string(FIND "${AP_NET_CONTENT}" "${AP_NET_ANCHOR}" AP_NET_OFFSET)
 if(AP_NET_OFFSET EQUAL -1)
  message(FATAL_ERROR "Native AP Ethernet API signature changed")
 endif()
 set(AP_NET_BRIDGE [=[static enum ethernet_hw_caps relay_ap_caps(const struct device *dev)
{ ARG_UNUSED(dev); return ETHERNET_PROMISC_MODE; }
static int relay_ap_config(const struct device *dev, enum ethernet_config_type type,
                           const struct ethernet_config *config)
{ ARG_UNUSED(dev); ARG_UNUSED(config); return type == ETHERNET_CONFIG_TYPE_PROMISC_MODE ? 0 : -ENOTSUP; }
]=])
 string(REPLACE "${AP_NET_ANCHOR}" "${AP_NET_BRIDGE}${AP_NET_ANCHOR}" AP_NET_CONTENT "${AP_NET_CONTENT}")
 string(REPLACE ".wifi_iface.send = mmnetif_tx_ap," ".wifi_iface.send = mmnetif_tx_ap,\n .wifi_iface.get_capabilities = relay_ap_caps,\n .wifi_iface.set_config = relay_ap_config," AP_NET_CONTENT "${AP_NET_CONTENT}")
 file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/relay_ap_net.c" "${AP_NET_CONTENT}")
 get_property(RELAY_LIBS GLOBAL PROPERTY ZEPHYR_LIBS)
 set(RELAY_PATCHED FALSE)
 foreach(LIB ${RELAY_LIBS})
  get_target_property(LIB_SOURCES ${LIB} SOURCES)
  if(AP_NET_SOURCE IN_LIST LIB_SOURCES)
   list(REMOVE_ITEM LIB_SOURCES "${AP_NET_SOURCE}")
   set_property(TARGET ${LIB} PROPERTY SOURCES "${LIB_SOURCES};${CMAKE_CURRENT_BINARY_DIR}/relay_ap_net.c")
   target_include_directories(${LIB} PRIVATE "${MORSE_MODULE}/drivers/wifi/morsemicro")
   set(RELAY_PATCHED TRUE)
  endif()
 endforeach()
 if(NOT RELAY_PATCHED)
  message(FATAL_ERROR "Native AP Ethernet target not found")
 endif()
endif()

if("$ENV{AP_MESH_AP_RELAY}" STREQUAL "1")
 include("${CMAKE_CURRENT_LIST_DIR}/radio_trace.cmake")
endif()
