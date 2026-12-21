#ifndef GDB_STUB_CONFIG_H
#define GDB_STUB_CONFIG_H

/* Feature configuration */
#define GDB_ENABLE_MEMORY_VALIDATION    1
#ifndef GDB_ENABLE_SINGLE_STEP
#define GDB_ENABLE_SINGLE_STEP          0
#endif
#ifndef GDB_ENABLE_WATCHPOINTS
#define GDB_ENABLE_WATCHPOINTS          0
#endif

/* FPU registers follow the build: reported when compiled for a hard-float target */
#ifndef GDB_ENABLE_FPU
#if defined(__ARM_FP)
#define GDB_ENABLE_FPU                  1
#else
#define GDB_ENABLE_FPU                  0
#endif
#endif

/* Breakpoint support - can be overridden by CMake with -DGDB_ENABLE_BREAKPOINTS=0/1 */
#ifndef GDB_ENABLE_BREAKPOINTS
#define GDB_ENABLE_BREAKPOINTS          0
#endif
/* DebugMonitor support - can be overridden by CMake with -DGDB_ENABLE_DEBUG_MONITOR=1 */
#ifndef GDB_ENABLE_DEBUG_MONITOR
#define GDB_ENABLE_DEBUG_MONITOR        0
#endif
/* DebugMonitor exception priority (0-15, lower = higher priority).
 * An IRQ that feeds the link (e.g. ETH RX) must have a higher priority
 * so it keeps running while the target is halted. */
#ifndef GDB_DEBUGMON_PRIORITY
#define GDB_DEBUGMON_PRIORITY           14
#endif

/* Symbol placed in the DebugMonitor vector: DebugMon_Handler for CMSIS
 * startup files, z_arm_debug_monitor (weak in Zephyr) for Zephyr. */
#ifndef GDB_DEBUGMON_HANDLER
#define GDB_DEBUGMON_HANDLER            DebugMon_Handler
#endif

#ifndef GDB_ENABLE_DEBUG_LOG
#define GDB_ENABLE_DEBUG_LOG            0
#endif

/* Packet buffers */
#ifndef GDB_RXBUF_SZ
#define GDB_RXBUF_SZ                    2048
#endif
#ifndef GDB_TXBUF_SZ
#define GDB_TXBUF_SZ                    2048
#endif

/* Kernel view limits */
#ifndef GDB_MAX_THREADS
#define GDB_MAX_THREADS                 64
#endif
#ifndef GDB_THREADS_XML_SZ
#define GDB_THREADS_XML_SZ              4096
#endif

/* Ring buffer sizes for the uIP transport (must be power of 2) */
#ifndef GDB_UIP_RXRING_SZ
#define GDB_UIP_RXRING_SZ              2048
#endif
#ifndef GDB_UIP_TXRING_SZ
#define GDB_UIP_TXRING_SZ              4096
#endif

/* uIP timer tick while halted (uIP retransmits after UIP_RTO ticks); the poll
 * count is used when no platform clock is injected */
#ifndef GDB_UIP_HALT_PERIOD_MS
#define GDB_UIP_HALT_PERIOD_MS         100U
#endif
#ifndef GDB_UIP_HALT_PERIOD_POLLS
#define GDB_UIP_HALT_PERIOD_POLLS      20000U
#endif

#endif
