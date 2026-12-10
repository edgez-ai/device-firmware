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
if("$ENV{AP_MESH_UDP_POWER}" STREQUAL "1")
 list(APPEND EXTRA_CONF_FILE "${CMAKE_CURRENT_LIST_DIR}/power.conf")
endif()
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(ap_mesh_us915)
set(SDK "${MORSE_MODULE}/submodules/mm-iot-sdk")
# Build a test-only source copy with an explicitly exported mmwlan* probe.
# No vendor source files or production targets are modified.
set(SHIM "${SDK}/framework/morselib/src/umac/umac_mmdrv_shim.c")
file(READ "${SHIM}" CONTENT)
file(READ "${CMAKE_CURRENT_LIST_DIR}/../src/vif_probe.inc" PROBE)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/ap_mesh_shim.c" "${CONTENT}\n${PROBE}")
set(COMMAND_SOURCE "${SDK}/framework/morselib/src/driver/morse_driver/command.c")
file(READ "${COMMAND_SOURCE}" COMMAND_CONTENT)
string(REPLACE "#define MM_MAX_COMMAND_RETRY 3" "#define MM_MAX_COMMAND_RETRY 3\nvolatile int mmwlan_edgez_add_if_fwret;" COMMAND_CONTENT "${COMMAND_CONTENT}")
string(REPLACE "status = (fw_ret == 0) ? MMWLAN_SUCCESS : MMWLAN_COMMAND_ERROR;" "status = (fw_ret == 0) ? MMWLAN_SUCCESS : MMWLAN_COMMAND_ERROR;\n        if (le16toh(cmd->hdr.message_id) == MORSE_CMD_ID_ADD_INTERFACE) mmwlan_edgez_add_if_fwret = fw_ret;" COMMAND_CONTENT "${COMMAND_CONTENT}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/ap_mesh_command.c" "${COMMAND_CONTENT}")
get_target_property(SOURCES morselib SOURCES)
list(REMOVE_ITEM SOURCES "${SHIM}" "${COMMAND_SOURCE}")
set_property(TARGET morselib PROPERTY SOURCES "${SOURCES};${CMAKE_CURRENT_BINARY_DIR}/ap_mesh_shim.c;${CMAKE_CURRENT_BINARY_DIR}/ap_mesh_command.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${SHIM}" "${COMMAND_SOURCE}" "${CMAKE_CURRENT_LIST_DIR}/../src/vif_probe.inc")
target_include_directories(morselib PRIVATE "${SDK}/framework/morselib/src/driver/morse_driver")
foreach(TARGET_NAME mmhostap morselib mmutils)
 target_include_directories(${TARGET_NAME} PRIVATE "${FIRMWARE_ROOT}/compat")
endforeach()
target_sources(app PRIVATE ../src/main.c ../src/udp_power.c)
include("${CMAKE_CURRENT_LIST_DIR}/../../ci_identity.cmake")
target_include_directories(app PRIVATE "${PAIR_IDENTITY_DIR}")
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
