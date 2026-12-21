# mcu-gdb-stub-config.cmake - find_package(mcu-gdb-stub)
#
# Provides the precompiled target mcu-gdb-stub::mcu-gdb-stub and
# mcu_gdb_stub_add_kernel_view(<target> RTX5|FREERTOS|ZEPHYR), which compiles
# a kernel view into one of your targets against your RTOS headers.

include(${CMAKE_CURRENT_LIST_DIR}/mcu-gdb-stub-targets.cmake)

get_filename_component(_mcu_gdb_stub_prefix "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
set(MCU_GDB_STUB_KERNEL_DIR "${_mcu_gdb_stub_prefix}/share/mcu-gdb-stub/kernel")
include(${CMAKE_CURRENT_LIST_DIR}/mcu_gdb_stub_kernel_view.cmake)

set(mcu-gdb-stub_FOUND TRUE)
