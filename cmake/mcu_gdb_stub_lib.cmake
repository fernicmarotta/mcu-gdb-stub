# mcu_gdb_stub_lib.cmake - single definition of the library sources, include
# dirs and implementation knobs. Included by the root CMakeLists.txt (the
# precompiled library) and by zephyr/CMakeLists.txt.
#
# The library has no options that change its contract: both transports and
# DebugMonitor support are always built, the FPU registers follow the
# toolchain (__ARM_FP). Optional implementation knobs (cmake variables):
#   MCU_GDB_STUB_DEBUGMON_PRIORITY  0-15 (default 14)
#   MCU_GDB_STUB_DEBUGMON_HANDLER   DebugMonitor vector symbol (default DebugMon_Handler)
#   MCU_GDB_STUB_MAX_THREADS        threads reported to GDB (default 64)

set(MCU_GDB_STUB_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")

set(MCU_GDB_STUB_SOURCES
    ${MCU_GDB_STUB_ROOT}/core/gdb_stub.c
    ${MCU_GDB_STUB_ROOT}/core/gdb_protocol_halt.c
    ${MCU_GDB_STUB_ROOT}/core/gdb_packet_parser.c
    ${MCU_GDB_STUB_ROOT}/core/gdb_packet_size.c
    ${MCU_GDB_STUB_ROOT}/core/gdb_features.c
    ${MCU_GDB_STUB_ROOT}/core/gdb_threads.c
    ${MCU_GDB_STUB_ROOT}/core/gdb_utils.c
    ${MCU_GDB_STUB_ROOT}/core/memory/gdb_memory_policy.c
    ${MCU_GDB_STUB_ROOT}/core/memory/gdb_memory_map.c
    ${MCU_GDB_STUB_ROOT}/arch/cortexm/gdb_arch_cortexm.c
    ${MCU_GDB_STUB_ROOT}/arch/cortexm/gdb_tdesc_cortexm.c
    ${MCU_GDB_STUB_ROOT}/arch/cortexm/gdb_debugmon.c
    ${MCU_GDB_STUB_ROOT}/arch/cortexm/gdb_fpb_dwt.c
    ${MCU_GDB_STUB_ROOT}/target/stm32h7/gdb_target_stm32h7.c
    ${MCU_GDB_STUB_ROOT}/transport/gdb_transport_uip.c
    ${MCU_GDB_STUB_ROOT}/third_party/uip/uip.c
    ${MCU_GDB_STUB_ROOT}/third_party/uip/uip_arp.c
)

set(MCU_GDB_STUB_INC_PUBLIC "${MCU_GDB_STUB_ROOT}/inc")

set(MCU_GDB_STUB_INC_PRIVATE
    ${MCU_GDB_STUB_ROOT}/inc/mcu-gdb-stub
    ${MCU_GDB_STUB_ROOT}/core
    ${MCU_GDB_STUB_ROOT}/core/memory
    ${MCU_GDB_STUB_ROOT}/arch
    ${MCU_GDB_STUB_ROOT}/arch/cortexm
    ${MCU_GDB_STUB_ROOT}/transport
    ${MCU_GDB_STUB_ROOT}/third_party/uip
)

# uIP is vendored unmodified: silence its known warnings here (unused symbols,
# and maybe-uninitialized false positives at -Og on tabptr in uip_arp.c)
set_source_files_properties(${MCU_GDB_STUB_ROOT}/third_party/uip/uip.c
                            PROPERTIES COMPILE_OPTIONS "-Wno-unused-label;-Wno-unused-const-variable")
set_source_files_properties(${MCU_GDB_STUB_ROOT}/third_party/uip/uip_arp.c
                            PROPERTIES COMPILE_OPTIONS "-Wno-maybe-uninitialized")

# gdb_debugmon.c uses r7 in inline asm: avoid the frame-pointer clash
set_source_files_properties(${MCU_GDB_STUB_ROOT}/arch/cortexm/gdb_debugmon.c
                            PROPERTIES COMPILE_OPTIONS "-fomit-frame-pointer")

# mcu_gdb_stub_apply_options(target)
function(mcu_gdb_stub_apply_options target)
    target_compile_definitions(${target} PRIVATE
        GDB_ARCH_CORTEXM=1
        GDB_ENABLE_DEBUG_MONITOR=1
        GDB_ENABLE_SINGLE_STEP=1
        GDB_ENABLE_BREAKPOINTS=1
        GDB_ENABLE_WATCHPOINTS=1
    )
    foreach(opt DEBUGMON_PRIORITY DEBUGMON_HANDLER MAX_THREADS)
        if(DEFINED MCU_GDB_STUB_${opt})
            target_compile_definitions(${target} PRIVATE GDB_${opt}=${MCU_GDB_STUB_${opt}})
        endif()
    endforeach()
endfunction()

set(MCU_GDB_STUB_KERNEL_DIR "${MCU_GDB_STUB_ROOT}/kernel")
include(${CMAKE_CURRENT_LIST_DIR}/mcu_gdb_stub_kernel_view.cmake)
