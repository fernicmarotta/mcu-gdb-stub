#ifndef GDB_KERNEL_FREERTOS_H
#define GDB_KERNEL_FREERTOS_H

#include <mcu-gdb-stub/gdb_kernel.h>
#include <stddef.h>

/* Read-only view of FreeRTOS (ARM_CM3 / ARM_CM4F / ARM_CM7 ports).
 * TCB_t and the task lists are private to tasks.c, so the consumer enables
 * configINCLUDE_FREERTOS_TASK_C_ADDITIONS_H=1 and puts this directory on the
 * include path: freertos_tasks_c_additions.h then exports gdb_freertos_layout. */
const gdb_kernel_ops_t *gdb_kernel_freertos(void);

typedef struct {
    void * const volatile *current_tcb;
    const void *ready_lists;        /* List_t[num_priorities] */
    size_t num_priorities;
    const void *delayed_list_1;
    const void *delayed_list_2;
    const void *pending_ready;
    const void *suspended;          /* NULL without INCLUDE_vTaskSuspend */
    const void *terminating;        /* NULL without INCLUDE_vTaskDelete */
    size_t tcb_top_of_stack;
    size_t tcb_priority;
    size_t tcb_name;
} gdb_freertos_layout_t;

extern const gdb_freertos_layout_t gdb_freertos_layout;

#endif
