#include "fault.hpp"

#include "psprecomp/runtime.hpp"

#include <cstdio>
#include <cstring>

extern "C" {
void motorstorm_fault_entry();
void motorstorm_fault(u32 *r, u32 *s);
extern u32 motorstorm_fault_vfp[33];
u32 motorstorm_fault_vfp[33]; // s0-s31, fpscr
}

namespace motorstorm::fault {
volatile u32 count, unknown;
Record records[kRecords];
namespace {
psprecomp::Runtime *runtime;
u32 used;
u8 stack[8192] __attribute__((aligned(8)));
ERRF_ExceptionData data;

// Addresses the game may use besides RAM; anything else reads as 0 and
// swallows writes, as the runtime's own checked access would report.
u8 *place(u32 address, u32 bytes) {
    // Not the runtime's canonical(): the uncached mirror is all this must undo.
    return runtime->memory().raw_pointer(address & 0x3FFFFFFFu, bytes);
}
u32 load(u32 address, u32 bytes) {
    u32 v = 0;
    if (const u8 *p = place(address, bytes)) std::memcpy(&v, p, bytes);
    return v;
}
void store(u32 address, u32 v, u32 bytes) {
    if (u8 *p = place(address, bytes)) std::memcpy(p, &v, bytes);
}
bool carry(u32 flags) { return (flags >> 29) & 1u; }

// Carries out the load or store at r[15]. r: r0-r15, cpsr. s: s0-s31.
bool carry_out(u32 *r, u32 *s, u32 i, u32 &first) {
    const u32 rn = (i >> 16) & 15u, rd = (i >> 12) & 15u;
    const bool before = i & (1u << 24), up = i & (1u << 23), back = i & (1u << 21), is_load = i & (1u << 20);
    const u32 base = r[rn] + (rn == 15u ? 8u : 0u);
    const auto finish = [&](u32 offset) { // single transfers: address, and the new base
        const u32 moved = up ? base + offset : base - offset;
        first = before ? moved : base;
        return moved;
    };
    if (((i >> 28) & 15u) == 15u) return false;
    if ((i & 0x0C000000u) == 0x04000000u) { // ldr, str, ldrb, strb
        u32 offset = i & 0xFFFu;
        if (i & (1u << 25)) {
            if (i & 0x10u) return false;
            const u32 n = (i >> 7) & 31u, m = r[i & 15u];
            switch ((i >> 5) & 3u) {
            case 0: offset = m << n; break;
            case 1: offset = n != 0u ? m >> n : 0u; break;
            case 2: offset = static_cast<u32>(static_cast<s32>(m) >> (n != 0u ? n : 31u)); break;
            default: offset = n != 0u ? (m >> n) | (m << (32u - n)) : (m >> 1) | (carry(r[16]) ? 0x80000000u : 0u); break;
            }
        }
        const u32 moved = finish(offset), bytes = (i & (1u << 22)) ? 1u : 4u;
        if (rd == 15u) return false;
        if (!is_load) store(first, r[rd], bytes);
        if (!before || back) r[rn] = moved;
        if (is_load) r[rd] = load(first, bytes);
        return true;
    }
    if ((i & 0x0E000090u) == 0x00000090u && (i & 0x60u) != 0u) { // halfwords, signed bytes, ldrd, strd
        const u32 offset = (i & (1u << 22)) ? ((i >> 4) & 0xF0u) | (i & 15u) : r[i & 15u];
        const u32 moved = finish(offset), kind = (i >> 5) & 3u;
        if (rd == 15u) return false;
        if (is_load) {
            const u32 v = kind == 1u ? load(first, 2) : kind == 2u ? static_cast<u32>(static_cast<s32>(static_cast<s8>(load(first, 1))))
                                                                   : static_cast<u32>(static_cast<s32>(static_cast<s16>(load(first, 2))));
            if (!before || back) r[rn] = moved;
            r[rd] = v;
        } else if (kind == 1u) {
            store(first, r[rd], 2);
            if (!before || back) r[rn] = moved;
        } else if (kind == 2u) { // ldrd
            const u32 a = load(first, 4), b = load(first + 4u, 4);
            if (!before || back) r[rn] = moved;
            r[rd] = a, r[rd + 1u] = b;
        } else {
            store(first, r[rd], 4), store(first + 4u, r[rd + 1u], 4);
            if (!before || back) r[rn] = moved;
        }
        return true;
    }
    if ((i & 0x0E000000u) == 0x08000000u) { // ldm, stm
        const u32 list = i & 0xFFFFu, n = static_cast<u32>(__builtin_popcount(list));
        if ((i & (1u << 22)) || (is_load && (list & 0x8000u))) return false;
        u32 at = up ? base + (before ? 4u : 0u) : base - n * 4u + (before ? 0u : 4u);
        first = at;
        const u32 moved = up ? base + n * 4u : base - n * 4u;
        u32 loaded[16];
        for (u32 k = 0; k < 16u; ++k) if (list & (1u << k)) {
            if (is_load) loaded[k] = load(at, 4); else store(at, r[k], 4);
            at += 4u;
        }
        if (back) r[rn] = moved;
        if (is_load) for (u32 k = 0; k < 15u; ++k) if (list & (1u << k)) r[k] = loaded[k];
        return true;
    }
    if ((i & 0x0E000E00u) == 0x0C000A00u) { // vldr, vstr, vldm, vstm
        const bool twice = i & 0x100u;
        const u32 bytes = (i & 0xFFu) * 4u, extra = (i >> 22) & 1u;
        u32 reg = twice ? ((extra << 4) | rd) * 2u : (rd << 1) | extra;
        u32 at, n;
        if (before && !back) at = up ? base + bytes : base - bytes, n = twice ? 2u : 1u;
        else {
            at = before ? base - bytes : base, n = bytes / 4u;
            if (back) r[rn] = up ? base + bytes : base - bytes;
        }
        first = at;
        for (u32 k = 0; k < n && reg < 32u; ++k, ++reg, at += 4u) {
            if (is_load) s[reg] = load(at, 4); else store(at, s[reg], 4);
        }
        return true;
    }
    return false;
}
} // namespace

void handle(u32 *r, u32 *s) {
    const u32 pc = r[15], i = *reinterpret_cast<const u32 *>(pc);
    u32 address = 0;
    const bool done = (r[16] & 0x20u) == 0u && carry_out(r, s, i, address); // ARM code only
    bool known = false;
    for (u32 k = 0; k < used && !known; ++k) known = records[k].pc == pc;
    if (!known && used < kRecords) records[used++] = {pc, address, i, runtime->cpu().pc, runtime->cpu().gpr[31]};
    if (!done) {
        ++unknown;
        if (FILE *f = std::fopen("sdmc:/arctic-edge/crash.txt", "w")) {
            std::fprintf(f, "pc %08lX instruction %08lX lr %08lX guest pc %08lX ra %08lX\n", pc, i, r[14],
                         static_cast<unsigned long>(runtime->cpu().pc), static_cast<unsigned long>(runtime->cpu().gpr[31]));
            for (u32 k = 0; k < 16u; ++k) std::fprintf(f, "r%lu %08lX\n", k, r[k]);
            std::fclose(f);
        }
        svcBreak(USERBREAK_PANIC);
    }
    count = count + 1u;
    r[15] = pc + 4u;
}

// Entered on `stack` with r1 = the thread's registers (r0-r12, sp, lr, pc, cpsr).
__asm__(R"(
    .arm
    .text
    .align 2
    .global motorstorm_fault_entry
motorstorm_fault_entry:
    mov r4, r1
    ldr r1, =motorstorm_fault_vfp
    mov r5, r1
    vstmia r1!, {s0-s31}
    vmrs r2, fpscr
    str r2, [r1]
    mov r0, r4
    mov r1, r5
    bl motorstorm_fault
    vldmia r5!, {s0-s31}
    ldr r2, [r5]
    vmsr fpscr, r2
    mov r1, r4
    ldr r2, [r1, #64]
    msr cpsr_f, r2
    ldr sp, [r1, #52]
    ldr lr, [r1, #56]
    ldr r2, [r1, #60]
    str r2, [sp, #-4]!
    ldm r1, {r0-r12}
    ldr pc, [sp], #4
    .ltorg
)");

void install(psprecomp::Runtime &rt) {
    runtime = &rt;
    threadOnException(reinterpret_cast<ExceptionHandler>(motorstorm_fault_entry), stack + sizeof stack, &data);
}

std::string self_test() {
    // The uncached mirror of a word of video memory nothing has used yet.
    const u32 base = 0x44000100u;
    auto &m = runtime->memory();
    std::string wrong;
    const u32 before = count;
    const auto word = [&](u32 k) { return m.load32(0x04000100u + k); };
    for (u32 k = 0; k < 64u; k += 4u) m.store32(0x04000100u + k, 0x81828384u + k);
    u32 a = 0, b = 0, c = base;
    __asm__ volatile("ldr %0, [%1, #4]" : "=r"(a) : "r"(base));
    if (a != 0x81828388u) {
        for (u32 k = 0; k < 64u; k += 4u) m.store32(0x04000100u + k, 0u);
        return count == before ? "no faults here (emulator)" : "ldr";
    }
    __asm__ volatile("ldrsh %0, [%1, #2]" : "=r"(a) : "r"(base));
    if (a != 0xFFFF8182u) wrong += "ldrsh ";
    __asm__ volatile("ldrb %0, [%1, %2, lsl #2]" : "=r"(a) : "r"(base), "r"(2u));
    if (a != 0x8Cu) wrong += "ldrb ";
    __asm__ volatile("ldr %0, [%1], #8\n ldr %2, [%1]" : "=&r"(a), "+r"(c), "=&r"(b));
    if (a != 0x81828384u || b != 0x8182838Cu || c != base + 8u) wrong += "ldr! ";
    __asm__ volatile("str %0, [%1, #16]\n strh %0, [%1, #20]\n strb %0, [%1, #24]" : : "r"(0x11223344u), "r"(base) : "memory");
    if (word(16) != 0x11223344u || word(20) != 0x81823344u || word(24) != 0x81828344u) wrong += "str ";
    float f = 0.0f, g = 0.0f;
    m.store32(0x04000120u, 0x3FC00000u), m.store32(0x04000124u, 0x40200000u);
    __asm__ volatile("vldr %0, [%2, #32]\n vldr %1, [%2, #36]\n vadd.f32 %0, %0, %1\n vstr %0, [%2, #40]" : "=&t"(f), "=&t"(g) : "r"(base) : "memory");
    if (f != 4.0f || g != 2.5f || word(40) != 0x40800000u) wrong += "vfp ";
    u32 copy[4];
    __asm__ volatile("vldmia %0, {s0-s3}\n vstmia %1, {s0-s3}\n add r3, %0, #48\n vstmia r3, {s0-s3}" : : "r"(base + 16u), "r"(copy)
                     : "r3", "s0", "s1", "s2", "s3", "memory");
    if (copy[0] != 0x11223344u || copy[3] != word(28) || std::memcmp(copy, m.raw_pointer(0x04000130u + 16u, 16u), 16u) != 0) wrong += "vldm ";
    __asm__ volatile("ldmia %1, {r2, r3}\n eor %0, r2, r3" : "=r"(a) : "r"(base) : "r2", "r3");
    if (a != (0x81828384u ^ 0x81828388u)) wrong += "ldm ";
    for (u32 k = 0; k < 96u; k += 4u) m.store32(0x04000100u + k, 0u);
    return wrong;
}
} // namespace motorstorm::fault

extern "C" void motorstorm_fault(u32 *r, u32 *s) { motorstorm::fault::handle(r, s); }
