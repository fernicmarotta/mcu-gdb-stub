# mcu-gdb-stub

A GDB Remote Serial Protocol stub that runs **inside** Cortex-M firmware, so you
can debug over the firmware's own UART, USB CDC or Ethernet link without a probe.

- **No RTOS dependency.** The core never includes RTOS headers or calls RTOS
  APIs. Everything environment-specific is injected at runtime.
- **Real halts without a probe.** On Cortex-M (ARMv7-M) it uses the
  DebugMonitor exception: hardware breakpoints (FPB), watchpoints (DWT),
  single-step and Ctrl-C.
- **Thread awareness through read-only kernel views** for Keil RTX5, Zephyr and
  FreeRTOS: they only read TCBs and kernel lists, they never call the kernel.
- **Any byte link.** Implement two callbacks (three more are optional) for your
  UART/USB driver, or use the bundled TCP transport built on uIP 1.0, which can
  share the Ethernet controller with your application's own network stack.

## How it fits together

The library ships **precompiled** for your Cortex-M toolchain, with a fixed ABI:
no RTOS headers, no build options in its public headers. Everything that depends
on your system is **injected** at runtime:

```c
#include <mcu-gdb-stub/gdb_stub.h>
#include <mcu-gdb-stub/gdb_target_stm32h7.h>
#include <gdb_kernel_freertos.h>          /* kernel view, compiled in your project */

static int my_poll_rx(void *buf, size_t max)  { /* non-blocking read   */ }
static int my_tx(const void *buf, size_t len) { /* write, return bytes */ }

static const gdb_link_ops_t     link     = { .poll_rx = my_poll_rx, .tx = my_tx };
static const gdb_platform_ops_t platform = { .watchdog_refresh = gdb_stm32h7_iwdg1_refresh };

void debug_init(void)
{
    gdb_stub_cfg_t cfg = {
        .platform = &platform,
        .link     = &link,                  /* or gdb_stub_eth_init(&eth_cfg) for TCP */
        .target   = gdb_target_stm32h7(),   /* or your own gdb_target_config_t */
        .kernel   = gdb_kernel_freertos(),  /* gdb_kernel_rtx5(), gdb_kernel_zephyr(), NULL */
    };
    gdb_stub_init(&cfg);
}

/* Call from a UART RX IRQ, a timer IRQ, a superloop or a thread. While the
 * target is halted, the DebugMonitor handler calls it by itself. */
void some_service_irq(void) { gdb_stub_poll(); }
```

Every injected callback may run inside the DebugMonitor exception: it must not
block and must not call the RTOS.

| Injected | Purpose |
|---|---|
| `gdb_platform_ops_t` | Optional clock for logs, watchdog refresh while halted |
| `gdb_link_ops_t` | `poll_rx`, `tx`, optional `tx_space`, `flush`, `on_resume` |
| `gdb_target_config_t` | Memory map: GDB memory-map and every access check |
| `gdb_kernel_ops_t` | `enumerate`, `info`, `current`, `read_regs` (read-only) |

### Kernel views

The only code that knows an RTOS. They ship as sources and you compile them in
your project, against your RTOS headers, then inject them. They only read TCBs
and kernel lists, never call the kernel. Writing one for another RTOS only needs
the public headers (`gdb_kernel.h`, `gdb_arch_cortexm.h`, `gdb_memory_policy.h`).

| Kernel | Requirements |
|---|---|
| RTX5 | Your `rtx_os.h` |
| Zephyr | Cortex-M with the PendSV switch, `CONFIG_THREAD_MONITOR=y`, single core |
| FreeRTOS | ARM_CM3 / ARM_CM4F / ARM_CM7 ports; `configINCLUDE_FREERTOS_TASK_C_ADDITIONS_H 1` so `tasks.c` exports the private TCB layout |

### Ethernet (uIP transport)

`gdb_stub_eth_init()` returns the link ops. The stub shares the controller with
your stack: either your RX ISR passes frames to `gdb_stub_eth_rx()`, or you
provide `poll_frame` and the stub pulls them. While halted the stub consumes every
frame so your driver keeps recycling DMA descriptors, and `dma_recover` lets you
restart RX DMA after resuming. Any IRQ that feeds the link must have a higher
priority than the DebugMonitor (14 by default).

## Building

`cmake/mcu_gdb_stub_lib.cmake` is the single list of sources and knobs used by
the library build and the Zephyr module. Build with your ARM toolchain file:

```sh
cmake -B build -DCMAKE_TOOLCHAIN_FILE=arm-none-eabi.cmake && cmake --build build
cmake --install build --prefix <prefix>
# or: conan create . -pr:h <cortex-m profile>
```

Implementation knobs (cmake variables): `MCU_GDB_STUB_DEBUGMON_PRIORITY` (14),
`MCU_GDB_STUB_DEBUGMON_HANDLER` (`DebugMon_Handler`), `MCU_GDB_STUB_MAX_THREADS` (64).
FPU registers follow the toolchain (`__ARM_FP`).

**Consuming it**

```cmake
find_package(mcu-gdb-stub REQUIRED)
target_link_libraries(firmware PRIVATE mcu-gdb-stub::mcu-gdb-stub)
mcu_gdb_stub_add_kernel_view(firmware FREERTOS)            # compiles the view in your target
mcu_gdb_stub_freertos_tasks_additions(freertos_kernel)     # FreeRTOS only: target building tasks.c
```

**Zephyr module** (add the repo to `west.yml` or `ZEPHYR_EXTRA_MODULES`): `CONFIG_MCU_GDB_STUB=y`.
The module builds the library and the Zephyr kernel view from source and provides
`z_arm_debug_monitor`, which Zephyr declares weak, so no patch or RAM vector table
is needed. Incompatible with `CONFIG_NULL_POINTER_EXCEPTION_DETECTION_DWT` and
`CONFIG_CORTEX_M_DEBUG_MONITOR_HOOK`. Tested against Zephyr v4.4.2.

**Host unit tests** (no RTOS needed): `tests/run_tests.sh`.

## License

Apache-2.0, see `LICENSE`. `third_party/uip` is uIP 1.0 by Adam Dunkels
(BSD-3-Clause), vendored unmodified.
