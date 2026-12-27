// Can the program catch a bad memory access and go on? Only a console can tell: Azahar has no such faults.
// The finished game needs it as the safety net for the memory accesses that ram.py leaves unchecked.
#pragma once
extern "C" { u32 g_fault[4]; void fault_handler(); u32 fault_load(u32); }
__asm__(R"(
    .arm
    .text
    .align 2
    .global fault_handler
fault_handler: @ r1 = the thread's registers. Counts, puts 0x1234 in r0, and goes on behind the access
    ldr r3, =g_fault
    ldr r2, [r3]
    add r2, r2, #1
    str r2, [r3]
    ldr r2, [r1, #60]
    str r2, [r3, #4]
    ldr r2, =fault_load + 4 @ not pc + 4: the pc the console reports is checked, not trusted
    str r2, [r1, #60]
    ldr r2, =0x1234
    str r2, [r1]
    ldr r2, [r1, #64]
    msr cpsr_f, r2
    ldr sp, [r1, #52]
    ldr lr, [r1, #56]
    ldr r2, [r1, #60]
    str r2, [sp, #-4]!
    ldm r1, {r0-r12}
    ldr pc, [sp], #4
    .ltorg
    .global fault_load
fault_load:
    ldr r0, [r0]
    bx lr
)");
static u8 g_fault_stack[4096] __attribute__((aligned(8))); static ERRF_ExceptionData g_fault_data;
static void fault_probe() {
    threadOnException((ExceptionHandler)fault_handler, g_fault_stack + sizeof g_fault_stack, &g_fault_data);
    const u64 t = svcGetSystemTick(); u32 right = 0;
    for (u32 i = 0; i < 100; ++i) right += fault_load(0x48000000u + i * 4) == 0x1234;
    say("fault test: caught %lu, right %lu, %.1f us each\n", (unsigned long)g_fault[0], (unsigned long)right, (svcGetSystemTick() - t) * 1e6 / SYSCLOCK_ARM11 / 100);
    if (g_fault[1] != (u32)fault_load && g_fault[0]) say(" pc off by %ld\n", (long)(g_fault[1] - (u32)fault_load));
    threadOnException(nullptr, nullptr, nullptr);
}
