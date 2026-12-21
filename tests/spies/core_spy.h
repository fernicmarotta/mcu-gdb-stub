#ifndef CORE_SPY_H
#define CORE_SPY_H

#include "mock_gdb_core.h"
#include <stdbool.h>

void core_spy_init(void);
void core_spy_arrange_kernel(const gdb_kernel_ops_t *kernel);
void core_spy_arrange_target(const gdb_target_config_t *target);
void core_spy_arrange_non_stop(bool enable);
bool core_spy_non_stop(void);
const char *core_spy_output(void);
const char *core_spy_last_payload(void);

#endif
