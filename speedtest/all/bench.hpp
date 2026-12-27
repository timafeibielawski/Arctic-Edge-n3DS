// Hardware counters of the ARM11 core, two at a time, and small memory benchmarks.
#pragma once
#include <3ds.h>
struct Pair { PerfCounterEvent a, b; const char *na, *nb; };
static const Pair kPairs[] = {
    {PERFCOUNTEREVT_CORE_INST_CACHE_MISS, PERFCOUNTEREVT_CORE_STALL_BY_LACK_OF_INST, "Imiss", "Istall"},
    {PERFCOUNTEREVT_CORE_STALL_BY_DATA_HAZARD, PERFCOUNTEREVT_CORE_STALL_BY_LSU_FULL, "Dstall", "LSUfull"},
    {PERFCOUNTEREVT_CORE_INST_MICRO_TLB_MISS, PERFCOUNTEREVT_CORE_DATA_MICRO_TLB_MISS, "IuTLB", "DuTLB"},
    {PERFCOUNTEREVT_CORE_MAIN_TLB_MISS, PERFCOUNTEREVT_CORE_EXTERNAL_REQUEST, "TLB", "ext"},
    {PERFCOUNTEREVT_CORE_DATA_CACHE_READ, PERFCOUNTEREVT_CORE_DATA_CACHE_READ_MISS, "Dread", "DRmiss"},
    {PERFCOUNTEREVT_CORE_DATA_CACHE_WRITE, PERFCOUNTEREVT_CORE_DATA_CACHE_WRITE_MISS, "Dwrite", "DWmiss"},
    {PERFCOUNTEREVT_CORE_INST_EXECUTED, PERFCOUNTEREVT_CORE_BRANCH_MISS_PREDICTED, "instr", "BRmiss"},
    {PERFCOUNTEREVT_CORE_DATA_CACHE_LINE_EVICTION, PERFCOUNTEREVT_CORE_PC_CHANGED, "evict", "PCchg"},
    {PERFCOUNTEREVT_CORE_STALL_BY_LACK_OF_INST, PERFCOUNTEREVT_CORE_STALL_BY_DATA_HAZARD, "Istall", "Dstall"}, // kStalls
};
constexpr int kPairCount = sizeof kPairs / sizeof *kPairs - 1, kStalls = kPairCount;
struct Perf {
    u64 sum[2]{}, at[2]{}; bool on{};
    static u32 get(u32 r) { u64 v = 0; svcControlPerformanceCounter(&v, PERFCOUNTEROP_GET_VALUE, r, 0); return (u32)v; }
    Result open(int p) {
        u64 o = 0; sum[0] = sum[1] = 0;
        Result rc = svcControlPerformanceCounter(&o, PERFCOUNTEROP_ENABLE, 0, 0);
        if (R_FAILED(rc)) return rc;
        svcControlPerformanceCounter(&o, PERFCOUNTEROP_SET_VIRTUAL_COUNTER_ENABLED, 0, 0);
        rc = svcControlPerformanceCounter(&o, PERFCOUNTEROP_SET_EVENT, 0, kPairs[p].a); if (R_FAILED(rc)) { close(); return rc; }
        rc = svcControlPerformanceCounter(&o, PERFCOUNTEROP_SET_EVENT, 1, kPairs[p].b); if (R_FAILED(rc)) { close(); return rc; }
        on = true; return 0;
    }
    void close() { u64 o = 0; on = false; svcControlPerformanceCounter(&o, PERFCOUNTEROP_DISABLE, 0, 0); }
    void start() { if (on) { at[0] = get(0); at[1] = get(1); } }
    void stop() { if (on) { const u32 a = get(0), b = get(1); sum[0] += u32(a - (u32)at[0]); sum[1] += u32(b - (u32)at[1]); } }
};
