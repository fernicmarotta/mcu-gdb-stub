/* Included at the end of FreeRTOS tasks.c (configINCLUDE_FREERTOS_TASK_C_ADDITIONS_H=1).
 * If the project already uses this hook, include this file from its own one. */
#ifndef GDB_FREERTOS_TASKS_C_ADDITIONS_H
#define GDB_FREERTOS_TASKS_C_ADDITIONS_H

#include <gdb_kernel_freertos.h>
#include <stddef.h>

#if defined(configNUMBER_OF_CORES) && (configNUMBER_OF_CORES > 1)
#error "gdb_kernel_freertos supports single-core FreeRTOS only"
#endif

const gdb_freertos_layout_t gdb_freertos_layout = {
    .current_tcb      = (void * const volatile *)&pxCurrentTCB,
    .ready_lists      = pxReadyTasksLists,
    .num_priorities   = configMAX_PRIORITIES,
    .delayed_list_1   = &xDelayedTaskList1,
    .delayed_list_2   = &xDelayedTaskList2,
    .pending_ready    = &xPendingReadyList,
#if (INCLUDE_vTaskSuspend == 1)
    .suspended        = &xSuspendedTaskList,
#endif
#if (INCLUDE_vTaskDelete == 1)
    .terminating      = &xTasksWaitingTermination,
#endif
    .tcb_top_of_stack = offsetof(TCB_t, pxTopOfStack),
    .tcb_priority     = offsetof(TCB_t, uxPriority),
    .tcb_name         = offsetof(TCB_t, pcTaskName),
};

#endif
