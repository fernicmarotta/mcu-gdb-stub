if(CONFIG_MCU_GDB_STUB)

include(${CMAKE_CURRENT_LIST_DIR}/../cmake/mcu_gdb_stub_lib.cmake)

# Bridge: Kconfig CONFIG_MCU_GDB_STUB_* -> MCU_GDB_STUB_* knobs
set(MCU_GDB_STUB_DEBUGMON_PRIORITY ${CONFIG_MCU_GDB_STUB_DEBUGMON_PRIORITY})
set(MCU_GDB_STUB_DEBUGMON_HANDLER z_arm_debug_monitor)
set(MCU_GDB_STUB_MAX_THREADS ${CONFIG_MCU_GDB_STUB_MAX_THREADS})

zephyr_library_named(mcu-gdb-stub)
zephyr_library_sources(${MCU_GDB_STUB_SOURCES})
zephyr_include_directories(${MCU_GDB_STUB_INC_PUBLIC})
zephyr_library_include_directories(${MCU_GDB_STUB_INC_PRIVATE})
mcu_gdb_stub_apply_options(${ZEPHYR_CURRENT_LIBRARY})

# The Zephyr kernel view is compiled here too: inside Zephyr everything is source
zephyr_library_sources(${MCU_GDB_STUB_KERNEL_DIR}/zephyr/gdb_kernel_zephyr.c)
zephyr_include_directories(${MCU_GDB_STUB_KERNEL_DIR}/zephyr)

endif()
