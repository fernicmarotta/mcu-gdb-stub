cmake_minimum_required(VERSION 3.25)
project(mcu-gdb-stub VERSION 1.0.0.0 DESCRIPTION "Gdb Stub for Micrcontrollers" LANGUAGES C)

include(cmake/mcu_gdb_stub_lib.cmake)
include(GNUInstallDirs)

# Precompiled library for the toolchain in use (Cortex-M, ARMv7-M)
add_library(${PROJECT_NAME} STATIC ${MCU_GDB_STUB_SOURCES})
add_library(${PROJECT_NAME}::${PROJECT_NAME} ALIAS ${PROJECT_NAME})
target_include_directories(${PROJECT_NAME}
    PUBLIC
        $<BUILD_INTERFACE:${MCU_GDB_STUB_INC_PUBLIC}>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        ${MCU_GDB_STUB_INC_PRIVATE}
)
target_compile_options(${PROJECT_NAME} PRIVATE -Wall -Wextra)
mcu_gdb_stub_apply_options(${PROJECT_NAME})

set(MCU_GDB_STUB_CMAKE_DIR ${CMAKE_INSTALL_LIBDIR}/cmake/${PROJECT_NAME})
set(MCU_GDB_STUB_SHARE_DIR ${CMAKE_INSTALL_DATADIR}/${PROJECT_NAME})

install(TARGETS ${PROJECT_NAME} EXPORT ${PROJECT_NAME}-targets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(DIRECTORY inc/mcu-gdb-stub DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT ${PROJECT_NAME}-targets NAMESPACE ${PROJECT_NAME}:: DESTINATION ${MCU_GDB_STUB_CMAKE_DIR})
install(FILES cmake/package/${PROJECT_NAME}-config.cmake cmake/mcu_gdb_stub_kernel_view.cmake
        DESTINATION ${MCU_GDB_STUB_CMAKE_DIR})
# Kernel views ship as sources: the consumer compiles them with its RTOS headers
install(DIRECTORY kernel DESTINATION ${MCU_GDB_STUB_SHARE_DIR})
install(FILES LICENSE DESTINATION ${MCU_GDB_STUB_SHARE_DIR})
install(FILES third_party/uip/LICENSE DESTINATION ${MCU_GDB_STUB_SHARE_DIR} RENAME LICENSE.uip)
