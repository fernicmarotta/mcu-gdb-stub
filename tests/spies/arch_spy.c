#include "arch_spy.h"
#include "journal.h"

static void fake_system_reset(int num_calls)
{
	(void)num_calls;
	journal_record(EV_SYSTEM_RESET, 0U);
}

void arch_spy_init(void)
{
	gdb_arch_system_reset_Stub(fake_system_reset);
	gdb_arch_send_target_xml_IgnoreAndReturn(0);
	gdb_arch_read_registers_IgnoreAndReturn(-1);
	gdb_arch_write_register_IgnoreAndReturn(-1);
	gdb_arch_write_registers_IgnoreAndReturn(-1);
}
