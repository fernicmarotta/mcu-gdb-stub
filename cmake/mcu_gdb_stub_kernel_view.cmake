# mcu_gdb_stub_kernel_view.cmake - kernel views are compiled by the consumer,
# against its own RTOS headers, and injected through gdb_stub_cfg_t.kernel.
# Expects MCU_GDB_STUB_KERNEL_DIR to point at the kernel/ sources.

# mcu_gdb_stub_add_kernel_view(<target> RTX5|FREERTOS|ZEPHYR)
function(mcu_gdb_stub_add_kernel_view target kernel)
    string(TOLOWER "${kernel}" _k)
    set(_dir "${MCU_GDB_STUB_KERNEL_DIR}/${_k}")
    if(NOT EXISTS "${_dir}/gdb_kernel_${_k}.c")
        message(FATAL_ERROR "mcu-gdb-stub: no kernel view '${kernel}' (RTX5 | FREERTOS | ZEPHYR)")
    endif()
    target_sources(${target} PRIVATE "${_dir}/gdb_kernel_${_k}.c")
    target_include_directories(${target} PUBLIC "${_dir}")
    if(TARGET mcu-gdb-stub::mcu-gdb-stub)
        target_link_libraries(${target} PUBLIC mcu-gdb-stub::mcu-gdb-stub)
    endif()
endfunction()

# FreeRTOS keeps TCB_t private: tasks.c must include freertos_tasks_c_additions.h
# (configINCLUDE_FREERTOS_TASK_C_ADDITIONS_H=1). Call this on the target that
# compiles tasks.c.
function(mcu_gdb_stub_freertos_tasks_additions freertos_target)
    target_include_directories(${freertos_target} PRIVATE "${MCU_GDB_STUB_KERNEL_DIR}/freertos")
    if(TARGET mcu-gdb-stub::mcu-gdb-stub)
        target_link_libraries(${freertos_target} PRIVATE mcu-gdb-stub::mcu-gdb-stub)
    endif()
endfunction()
