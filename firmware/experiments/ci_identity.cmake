# Include after project/framework initialization; no shared SDK modifications.
get_filename_component(PAIR_FIRMWARE_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(PAIR_IDENTITY_DIR "${CMAKE_BINARY_DIR}/pair_identity")
execute_process(COMMAND "${Python3_EXECUTABLE}"
  "${PAIR_FIRMWARE_ROOT}/scripts/experiment_pair.py" identity
  --header "${PAIR_IDENTITY_DIR}/pair_build.h"
  COMMAND_ERROR_IS_FATAL ANY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${PAIR_FIRMWARE_ROOT}/scripts/experiment_pair.py"
  "${CMAKE_CURRENT_LIST_DIR}/pair.json"
  "${CMAKE_CURRENT_LIST_DIR}/include/halow_power_test.h")
