# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.16)
get_filename_component(FIRMWARE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/platforms")
if(NOT EXISTS "${CMAKE_CURRENT_LIST_DIR}/platforms/esp-halow")
 file(CREATE_LINK "${FIRMWARE_ROOT}/esp32/platforms/esp-halow" "${CMAKE_CURRENT_LIST_DIR}/platforms/esp-halow" SYMBOLIC)
endif()
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(hc33_ap_mesh_probe)
