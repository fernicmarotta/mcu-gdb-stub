#include "debugmon_spy.h"
#include "journal.h"
#include <string.h>

#define CORE_REG_LAST   12
#define REG_SP          13
#define REG_LR          14
#define REG_PC          15
#define REG_XPSR        16
#define HALTED_SP       0x24001000U
#define HALTED_LR       0x08000101U
#define HALTED_XPSR     0x01000000U
#define FIRST_GPR_VALUE 0x100U

volatile gdb_debugmon_context_t gdb_app_context;
volatile int gdb_app_halted;
volatile int gdb_halt_notify;
volatile uint32_t gdb_bp_step_addr;
volatile int gdb_bp_step_resume;

typedef struct {
	bool probe_attached;
	uint32_t entry_pc;
	void (*halt_loop_body)(void);
} debugmon_spy_state_t;

static debugmon_spy_state_t state;

static void fill_context(uint32_t pc)
{
	for (int i = 0; i <= CORE_REG_LAST; i++) {
		gdb_app_context.r[i] = FIRST_GPR_VALUE + (uint32_t)i;
	}
	gdb_app_context.sp = HALTED_SP;
	gdb_app_context.lr = HALTED_LR;
	gdb_app_context.pc = pc;
	gdb_app_context.xpsr = HALTED_XPSR;
}

static int fake_halt(int num_calls)
{
	(void)num_calls;
	if (state.probe_attached) {
		return -1;
	}
	journal_record(EV_DEBUGMON_HALT, 0U);
	if (state.halt_loop_body != NULL) {
		fill_context(state.entry_pc);
		gdb_app_halted = 1;
		gdb_halt_notify = 1;
		state.halt_loop_body();
	}
	return 0;
}

static void fake_resume(int num_calls)
{
	(void)num_calls;
	gdb_app_halted = 0;
	journal_record(EV_DEBUGMON_RESUME, 0U);
}

static void fake_step(int num_calls)
{
	(void)num_calls;
	gdb_app_halted = 0;
	journal_record(EV_DEBUGMON_STEP, 0U);
}

static int fake_write_register(int reg_num, uint32_t value, int num_calls)
{
	(void)num_calls;
	if (reg_num >= 0 && reg_num <= CORE_REG_LAST) {
		gdb_app_context.r[reg_num] = value;
	} else if (reg_num == REG_SP) {
		gdb_app_context.sp = value;
	} else if (reg_num == REG_LR) {
		gdb_app_context.lr = value;
	} else if (reg_num == REG_PC) {
		gdb_app_context.pc = value;
	} else if (reg_num == REG_XPSR) {
		gdb_app_context.xpsr = value;
	} else {
		return -1;
	}
	return 0;
}

void debugmon_spy_init(void)
{
	memset(&state, 0, sizeof(state));
	memset((void *)&gdb_app_context, 0, sizeof(gdb_app_context));
	gdb_app_halted = 0;
	gdb_halt_notify = 0;
	gdb_bp_step_addr = 0;
	gdb_bp_step_resume = 0;
	gdb_debugmon_enable_Ignore();
	gdb_debugmon_halt_Stub(fake_halt);
	gdb_debugmon_resume_Stub(fake_resume);
	gdb_debugmon_step_Stub(fake_step);
	gdb_debugmon_write_register_Stub(fake_write_register);
}

void debugmon_spy_arrange_halted_at(uint32_t pc)
{
	fill_context(pc);
	gdb_app_halted = 1;
}

void debugmon_spy_arrange_probe_attached(void)
{
	state.probe_attached = true;
}

void debugmon_spy_arrange_entry(void (*halt_loop_body)(void))
{
	state.halt_loop_body = halt_loop_body;
	state.entry_pc = 0x08000200U;
}
