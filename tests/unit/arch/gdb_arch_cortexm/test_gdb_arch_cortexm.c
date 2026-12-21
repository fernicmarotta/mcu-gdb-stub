#include "unity.h"
#include "gdb_arch.h"
#include "gdb_arch_cortexm.h"
#include "gdb_tdesc_cortexm.h"
#include "gdb_utils.h"
#include "gdb_packet_size.h"
#include "mock_gdb_core.h"
#include "mock_gdb_memory_policy.h"
#include "mock_gdb_debugmon.h"
#include "core_spy.h"
#include "memory_spy.h"
#include "debugmon_spy.h"
#include "kernel_spy.h"
#include <string.h>

#define BASIC_FRAME_WORDS   8U
#define FPU_FRAME_WORDS     26U
#define FRAME_R12_INDEX     4U
#define FRAME_PC_INDEX      6U
#define FRAME_XPSR_INDEX    7U
#define FRAME_FPSCR_INDEX   24U
#define R4_R11_WORDS        8U
#define WORD_SIZE           4U
#define S16_S31_WORDS       16U
#define FRAME_FIRST_VALUE   0x1000U
#define SAVED_R4_VALUE      0x40U
#define SAVED_S16_VALUE     0x3000U
#define EXC_RETURN_BASIC    0xFFFFFFFDU
#define EXC_RETURN_FPU      0xFFFFFFEDU
#define XPSR_THUMB          0x01000000U
#define XPSR_STACK_ALIGNED  0x00000200U
#define HALTED_PC           0x08000200U
#define HALTED_SP           0x24001000U
#define CURRENT_ID          0x24004000U
#define OTHER_ID            0x24005000U
#define OTHER_PC            0x08000400U
#define INVALID_FRAME       0x10U
#define PLACEHOLDER_LR      0xFFFFFFFFU
#define WRITTEN_VALUE       0xDEADBEEFU
#define REG_D1              18
#define REG_FPSCR           33
#define FPU_WORD_D1_LO      2U
#define FPU_WORD_D1_HI      3U
#define FPU_WORD_FPSCR      32U
#define XPSR_WITHOUT_THUMB  0x20000000U
#define D1_LOW_WORD         0x11111111U
#define D1_HIGH_WORD        0x22222222U

static uint32_t frame[FPU_FRAME_WORDS];
static uint32_t saved_s16_s31[S16_S31_WORDS];
static uint32_t regs[GDB_CORTEXM_NUM_REGS];
static gdb_cortexm_switch_ctx_t ctx;

static void given_basic_frame(void)
{
	for (uint32_t i = 0; i < BASIC_FRAME_WORDS; i++) {
		frame[i] = FRAME_FIRST_VALUE + i;
	}
	frame[FRAME_XPSR_INDEX] = XPSR_THUMB;
	for (uint32_t i = 0; i < R4_R11_WORDS; i++) {
		ctx.r4_r11[i] = SAVED_R4_VALUE + i;
	}
	ctx.exc_return = EXC_RETURN_BASIC;
	ctx.hw_frame = (uint32_t)(uintptr_t)frame;
	ctx.s16_s31 = NULL;
	memory_spy_arrange_readable(frame, sizeof(frame));
}

static void given_fpu_frame_with_alignment_padding(void)
{
	given_basic_frame();
	for (uint32_t i = 0; i < FPU_FRAME_WORDS; i++) {
		frame[i] = FRAME_FIRST_VALUE + i;
	}
	frame[FRAME_XPSR_INDEX] = XPSR_THUMB | XPSR_STACK_ALIGNED;
	for (uint32_t i = 0; i < S16_S31_WORDS; i++) {
		saved_s16_s31[i] = SAVED_S16_VALUE + i;
	}
	ctx.exc_return = EXC_RETURN_FPU;
	ctx.s16_s31 = saved_s16_s31;
}

static void given_halted_kernel_with_two_threads(void)
{
	uint32_t other_regs[GDB_CORTEXM_NUM_REGS] = { 0 };

	other_regs[GDB_CORTEXM_REG_PC] = OTHER_PC;
	kernel_spy_arrange_thread(CURRENT_ID, "main", 0, GDB_THREAD_STATE_RUNNING);
	kernel_spy_arrange_thread(OTHER_ID, "worker", 1, GDB_THREAD_STATE_READY);
	kernel_spy_arrange_current(CURRENT_ID);
	kernel_spy_arrange_registers(OTHER_ID, other_regs, GDB_CORTEXM_NUM_REGS);
	core_spy_arrange_kernel(kernel_spy_ops());
	debugmon_spy_arrange_halted_at(HALTED_PC);
}

static void given_current_registers(void)
{
	gdb_arch_read_registers(CURRENT_ID, regs, GDB_CORTEXM_NUM_REGS);
}

void setUp(void)
{
	core_spy_init();
	memory_spy_init();
	debugmon_spy_init();
	kernel_spy_init();
	memset(frame, 0, sizeof(frame));
	memset(regs, 0, sizeof(regs));
	memset(&ctx, 0, sizeof(ctx));
}

void tearDown(void)
{
}

void test_GIVEN_basic_frame_WHEN_decoded_THEN_hardware_stacked_registers_restored(void)
{
	/* Arrange */
	given_basic_frame();

	/* Act */
	gdb_cortexm_regs_from_switch(&ctx, regs, GDB_CORTEXM_NUM_REGS);

	/* Assert */
	TEST_ASSERT_EQUAL_HEX32(FRAME_FIRST_VALUE, regs[GDB_CORTEXM_REG_R0]);
	TEST_ASSERT_EQUAL_HEX32(FRAME_FIRST_VALUE + FRAME_R12_INDEX, regs[GDB_CORTEXM_REG_R12]);
	TEST_ASSERT_EQUAL_HEX32(FRAME_FIRST_VALUE + FRAME_PC_INDEX, regs[GDB_CORTEXM_REG_PC]);
}

void test_GIVEN_basic_frame_WHEN_decoded_THEN_saved_r4_to_r11_used(void)
{
	/* Arrange */
	given_basic_frame();

	/* Act */
	gdb_cortexm_regs_from_switch(&ctx, regs, GDB_CORTEXM_NUM_REGS);

	/* Assert */
	TEST_ASSERT_EQUAL_HEX32(SAVED_R4_VALUE, regs[GDB_CORTEXM_REG_R4]);
	TEST_ASSERT_EQUAL_HEX32(SAVED_R4_VALUE + R4_R11_WORDS - 1U, regs[GDB_CORTEXM_REG_R11]);
}

void test_GIVEN_basic_frame_WHEN_decoded_THEN_sp_points_above_the_frame(void)
{
	/* Arrange */
	given_basic_frame();

	/* Act */
	gdb_cortexm_regs_from_switch(&ctx, regs, GDB_CORTEXM_NUM_REGS);

	/* Assert */
	TEST_ASSERT_EQUAL_HEX32(ctx.hw_frame + BASIC_FRAME_WORDS * WORD_SIZE, regs[GDB_CORTEXM_REG_SP]);
}

void test_GIVEN_fpu_frame_with_alignment_padding_WHEN_decoded_THEN_sp_skips_frame_and_padding(void)
{
	/* Arrange */
	given_fpu_frame_with_alignment_padding();

	/* Act */
	gdb_cortexm_regs_from_switch(&ctx, regs, GDB_CORTEXM_NUM_REGS);

	/* Assert */
	TEST_ASSERT_EQUAL_HEX32(ctx.hw_frame + FPU_FRAME_WORDS * WORD_SIZE + WORD_SIZE, regs[GDB_CORTEXM_REG_SP]);
}

void test_GIVEN_fpu_frame_WHEN_decoded_THEN_s0_and_fpscr_taken_from_the_frame(void)
{
	/* Arrange */
	given_fpu_frame_with_alignment_padding();

	/* Act */
	gdb_cortexm_regs_from_switch(&ctx, regs, GDB_CORTEXM_NUM_REGS);

	/* Assert */
	TEST_ASSERT_EQUAL_HEX32(frame[BASIC_FRAME_WORDS], regs[GDB_CORTEXM_REG_D0_LO]);
	TEST_ASSERT_EQUAL_HEX32(frame[FRAME_FPSCR_INDEX], regs[GDB_CORTEXM_REG_FPSCR]);
}

void test_GIVEN_fpu_frame_WHEN_decoded_THEN_s16_to_s31_taken_from_the_saved_context(void)
{
	/* Arrange */
	given_fpu_frame_with_alignment_padding();

	/* Act */
	gdb_cortexm_regs_from_switch(&ctx, regs, GDB_CORTEXM_NUM_REGS);

	/* Assert */
	TEST_ASSERT_EQUAL_HEX32(SAVED_S16_VALUE, regs[GDB_CORTEXM_REG_D8_LO]);
	TEST_ASSERT_EQUAL_HEX32(SAVED_S16_VALUE + S16_S31_WORDS - 1U, regs[GDB_CORTEXM_REG_D15_HI]);
}

void test_GIVEN_frame_outside_memory_WHEN_decoded_THEN_rejected(void)
{
	/* Arrange */
	given_basic_frame();
	ctx.hw_frame = INVALID_FRAME;

	/* Act */
	int result = gdb_cortexm_regs_from_switch(&ctx, regs, GDB_CORTEXM_NUM_REGS);

	/* Assert */
	TEST_ASSERT_NOT_EQUAL(0, result);
}

void test_GIVEN_halted_target_WHEN_current_thread_read_THEN_debugmon_context_reported(void)
{
	/* Arrange */
	given_halted_kernel_with_two_threads();

	/* Act */
	gdb_arch_read_registers(CURRENT_ID, regs, GDB_CORTEXM_NUM_REGS);

	/* Assert */
	TEST_ASSERT_EQUAL_HEX32(HALTED_PC, regs[GDB_CORTEXM_REG_PC]);
}

void test_GIVEN_halted_target_WHEN_other_thread_read_THEN_kernel_view_reported(void)
{
	/* Arrange */
	given_halted_kernel_with_two_threads();

	/* Act */
	gdb_arch_read_registers(OTHER_ID, regs, GDB_CORTEXM_NUM_REGS);

	/* Assert */
	TEST_ASSERT_EQUAL_HEX32(OTHER_PC, regs[GDB_CORTEXM_REG_PC]);
}

void test_GIVEN_running_target_without_kernel_WHEN_registers_read_THEN_placeholder_reported(void)
{
	/* Arrange */

	/* Act */
	gdb_arch_read_registers(CURRENT_ID, regs, GDB_CORTEXM_NUM_REGS);

	/* Assert */
	TEST_ASSERT_EQUAL_HEX32(PLACEHOLDER_LR, regs[GDB_CORTEXM_REG_LR]);
}

void test_GIVEN_halted_target_WHEN_core_register_written_THEN_context_updated(void)
{
	/* Arrange */
	uint32_t value = WRITTEN_VALUE;
	debugmon_spy_arrange_halted_at(HALTED_PC);

	/* Act */
	gdb_arch_write_register(0U, GDB_CORTEXM_REG_R0, (const uint8_t *)&value, sizeof(value));

	/* Assert */
	TEST_ASSERT_EQUAL_HEX32(WRITTEN_VALUE, gdb_app_context.r[0]);
}

void test_GIVEN_halted_target_WHEN_sp_moved_THEN_rejected_because_the_frame_lives_there(void)
{
	/* Arrange */
	uint32_t value = HALTED_SP + WORD_SIZE;
	debugmon_spy_arrange_halted_at(HALTED_PC);

	/* Act */
	int result = gdb_arch_write_register(0U, GDB_CORTEXM_REG_SP, (const uint8_t *)&value, sizeof(value));

	/* Assert */
	TEST_ASSERT_NOT_EQUAL(0, result);
	TEST_ASSERT_EQUAL_HEX32(HALTED_SP, gdb_app_context.sp);
}

void test_GIVEN_halted_target_WHEN_xpsr_written_without_thumb_THEN_thumb_bit_kept(void)
{
	/* Arrange */
	uint32_t value = XPSR_WITHOUT_THUMB;
	debugmon_spy_arrange_halted_at(HALTED_PC);

	/* Act */
	gdb_arch_write_register(0U, GDB_CORTEXM_REG_XPSR, (const uint8_t *)&value, sizeof(value));

	/* Assert */
	TEST_ASSERT_EQUAL_HEX32(XPSR_WITHOUT_THUMB | XPSR_THUMB, gdb_app_context.xpsr);
}

void test_GIVEN_halted_target_WHEN_double_register_written_THEN_both_fpu_words_updated(void)
{
	/* Arrange */
	const uint32_t value[2] = { D1_LOW_WORD, D1_HIGH_WORD };
	debugmon_spy_arrange_halted_at(HALTED_PC);

	/* Act */
	gdb_arch_write_register(0U, REG_D1, (const uint8_t *)value, sizeof(value));

	/* Assert */
	TEST_ASSERT_EQUAL_HEX32(value[0], gdb_app_context.fpu[FPU_WORD_D1_LO]);
	TEST_ASSERT_EQUAL_HEX32(value[1], gdb_app_context.fpu[FPU_WORD_D1_HI]);
}

void test_GIVEN_halted_target_WHEN_fpscr_written_THEN_fpu_status_updated(void)
{
	/* Arrange */
	uint32_t value = WRITTEN_VALUE;
	debugmon_spy_arrange_halted_at(HALTED_PC);

	/* Act */
	gdb_arch_write_register(0U, REG_FPSCR, (const uint8_t *)&value, sizeof(value));

	/* Assert */
	TEST_ASSERT_EQUAL_HEX32(WRITTEN_VALUE, gdb_app_context.fpu[FPU_WORD_FPSCR]);
}

void test_GIVEN_running_target_WHEN_register_written_THEN_rejected(void)
{
	/* Arrange */
	uint32_t value = WRITTEN_VALUE;

	/* Act */
	int result = gdb_arch_write_register(0U, GDB_CORTEXM_REG_R0, (const uint8_t *)&value, sizeof(value));

	/* Assert */
	TEST_ASSERT_NOT_EQUAL(0, result);
}

void test_GIVEN_halted_target_WHEN_all_registers_written_with_same_sp_THEN_applied(void)
{
	/* Arrange */
	given_halted_kernel_with_two_threads();
	given_current_registers();
	regs[GDB_CORTEXM_REG_R0] = WRITTEN_VALUE;

	/* Act */
	int result = gdb_arch_write_registers(CURRENT_ID, regs, GDB_CORTEXM_NUM_REGS);

	/* Assert */
	TEST_ASSERT_EQUAL_INT(0, result);
	TEST_ASSERT_EQUAL_HEX32(WRITTEN_VALUE, gdb_app_context.r[0]);
}

void test_GIVEN_halted_target_WHEN_all_registers_written_with_another_sp_THEN_rejected(void)
{
	/* Arrange */
	given_halted_kernel_with_two_threads();
	given_current_registers();
	regs[GDB_CORTEXM_REG_SP] = HALTED_SP + WORD_SIZE;

	/* Act */
	int result = gdb_arch_write_registers(CURRENT_ID, regs, GDB_CORTEXM_NUM_REGS);

	/* Assert */
	TEST_ASSERT_NOT_EQUAL(0, result);
}
