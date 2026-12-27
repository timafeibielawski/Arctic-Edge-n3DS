#include "motorstorm.hpp"

#include "p3p3ds/hle/hle_modules.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <map>
#include <memory>
#include <set>

namespace p3p3ds::hle {

// Thread calls Persona 3 never makes.
struct ThreadManagerExtra {
    static std::int32_t terminate(ThreadManager &tm, psprecomp::Runtime &rt, std::int32_t uid, bool remove) {
        auto *t = tm.get_thread(uid);
        if (uid == 0 || uid == tm.current_thread_id_) return SCE_KERNEL_ERROR_ILLEGAL_THID;
        if (t == nullptr) return SCE_KERNEL_ERROR_UNKNOWN_THID;
        const bool ran = t->status != InternalThreadState::Dormant && t->status != InternalThreadState::Stopped;
        if (!ran && !remove) return SCE_KERNEL_ERROR_DORMANT;
        if (ran) {
            tm.memory_ = &rt.memory();
            tm.remove_ready(uid);
            tm.remove_from_object(*t);
            t->wait = {};
            t->callback.reset();
            t->guest_calls.clear();
            t->status = InternalThreadState::Stopped;
            t->exit_status = kernel_error(0x800201ACu); // THREAD_TERMINATED
            tm.wake_host_waiters(rt, WaitType::ThreadEnd, uid, t->exit_status);
            for (auto &[id, mutex] : tm.mutexes_) {
                if (mutex.count == 0 || mutex.owner != uid) continue;
                mutex.count = 0;
                mutex.owner = 0;
                tm.release_mutex_waiters(rt, mutex);
            }
        }
        return remove ? tm.delete_thread(uid) : 0;
    }
    static std::int32_t try_lock(ThreadManager &tm, std::int32_t uid, std::int32_t count) {
        const auto it = tm.mutexes_.find(uid);
        if (it == tm.mutexes_.end()) return SCE_KERNEL_ERROR_MUTEX_NOT_FOUND;
        auto &m = it->second;
        const bool recursive = (m.attr & 0x200u) != 0u;
        if (count <= 0 || (count != 1 && !recursive)) return SCE_KERNEL_ERROR_ILLEGAL_COUNT;
        const auto me = tm.current_thread_id_;
        if (m.count != 0 && m.owner != me) return SCE_KERNEL_ERROR_MUTEX_LOCKED;
        if (m.count != 0 && !recursive) return SCE_KERNEL_ERROR_MUTEX_RECURSIVE;
        m.count += count;
        m.owner = me;
        return 0;
    }
    static std::int32_t cancel_sema(ThreadManager &tm, psprecomp::Runtime &rt, std::int32_t uid, std::int32_t count,
                                    std::uint32_t waiters_ptr) {
        const auto it = tm.semas_.find(uid);
        if (it == tm.semas_.end()) return SCE_KERNEL_ERROR_UNKNOWN_SEMID;
        auto &sema = it->second;
        if (count > sema.max) return SCE_KERNEL_ERROR_ILLEGAL_COUNT;
        const auto woken = tm.fail_waiters(rt, sema.waiters, SCE_KERNEL_ERROR_WAIT_CANCEL);
        sema.count = count < 0 ? sema.init : count;
        if (waiters_ptr != 0u && rt.memory().contains(waiters_ptr, 4u))
            rt.memory().store32(waiters_ptr, static_cast<std::uint32_t>(woken));
        return 0;
    }
    static std::vector<std::int32_t> ids(ThreadManager &tm, std::uint32_t type) {
        std::vector<std::int32_t> out;
        const auto all = [&out](const auto &map) { for (const auto &entry : map) out.push_back(entry.first); };
        if (type == 1u) all(tm.threads_);
        else if (type == 2u) all(tm.semas_);
        else if (type == 3u) all(tm.event_flags_);
        else if (type == 8u) all(tm.callbacks_);
        return out;
    }
};

} // namespace p3p3ds::hle

namespace motorstorm {
using psprecomp::AllegrexContext;
using psprecomp::Runtime;
using p3p3ds::KernelState;
using p3p3ds::hle::ThreadManagerExtra;

bool skip_intro = false;
void (*log)(const std::string &) = [](const std::string &line) { std::printf("%s\n", line.c_str()); };

namespace {

std::int32_t s(std::uint32_t v) { return static_cast<std::int32_t>(v); }
std::uint32_t u(std::int32_t v) { return static_cast<std::uint32_t>(v); }

void put(Runtime &rt, std::uint32_t at, std::uint32_t value) {
    if (at != 0u && rt.memory().contains(at, 4u)) rt.memory().store32(at, value);
}
std::string text(Runtime &rt, std::uint32_t at, std::uint32_t max = 256u) {
    std::string out;
    for (std::uint32_t i = 0; at != 0u && i < max && rt.memory().contains(at + i, 1u); ++i) {
        const auto c = static_cast<char>(rt.memory().load8(at + i));
        if (c == '\0') break;
        out += c;
    }
    return out;
}

// Variable pools: the bookkeeping stays on the host, first fit in address order.
struct Pool {
    std::int32_t block{};
    std::uint32_t base{}, size{};
    std::map<std::uint32_t, std::uint32_t> used; // offset -> size
    std::uint32_t allocate(std::uint32_t bytes) {
        bytes = (bytes + 7u) & ~7u;
        std::uint32_t at = 0u;
        for (const auto &[offset, length] : used) {
            if (offset - at >= bytes) break;
            at = offset + length;
        }
        if (bytes == 0u || at > size || size - at < bytes) return 0u;
        used[at] = bytes;
        return base + at;
    }
};

constexpr std::uint32_t kVolatileBase = 0x08400000u, kVolatileSize = 0x00400000u;

void install_kernel(Runtime &rt, KernelState &kernel) {
    auto &tm = kernel.threads();
    const auto thread = [&rt](std::uint32_t nid, Runtime::HleFunction fn) { rt.register_hle("ThreadManForUser", nid, std::move(fn)); };
    const auto sysmem = [&rt](std::uint32_t nid, Runtime::HleFunction fn) { rt.register_hle("SysMemUserForUser", nid, std::move(fn)); };
    const auto ok = [](Runtime &, AllegrexContext &c) { c.set_gpr(2, 0u); };

    sysmem(0xFE707FDFu, [&kernel](Runtime &r, AllegrexContext &c) { // sceKernelAllocMemoryBlock
        c.set_gpr(2, u(kernel.sysmem().alloc_partition_memory(2u, text(r, c.gpr[4], 31u), c.gpr[5], c.gpr[6], 0u)));
    });
    sysmem(0xDB83A952u, [&kernel](Runtime &r, AllegrexContext &c) { // sceKernelGetMemoryBlockAddr
        const auto address = kernel.sysmem().get_block_head_addr(s(c.gpr[4]));
        put(r, c.gpr[5], address);
        c.set_gpr(2, address != 0u ? 0u : u(p3p3ds::hle::SCE_KERNEL_ERROR_UNKNOWN_UID));
    });
    sysmem(0x50F61D8Au, [&kernel](Runtime &, AllegrexContext &c) { // sceKernelFreeMemoryBlock
        c.set_gpr(2, u(kernel.sysmem().free_partition_memory(s(c.gpr[4]))));
    });
    sysmem(0x7591C7DBu, [&kernel](Runtime &, AllegrexContext &c) { kernel.set_compiled_sdk_version(c.gpr[4]); c.set_gpr(2, 0u); });
    sysmem(0x35669D4Cu, [&kernel](Runtime &, AllegrexContext &c) { kernel.set_compiled_sdk_version(c.gpr[4]); c.set_gpr(2, 0u); });
    sysmem(0x1B4217BCu, [&kernel](Runtime &, AllegrexContext &c) { kernel.set_compiled_sdk_version(c.gpr[4]); c.set_gpr(2, 0u); });
    sysmem(0x91DE343Cu, [&kernel](Runtime &, AllegrexContext &c) { kernel.set_compiled_sdk_version(c.gpr[4]); c.set_gpr(2, 0u); });

    thread(0xDB738F35u, [&tm](Runtime &r, AllegrexContext &c) { // sceKernelGetSystemTime
        put(r, c.gpr[4], static_cast<std::uint32_t>(tm.now()));
        put(r, c.gpr[4] + 4u, static_cast<std::uint32_t>(tm.now() >> 32u));
        c.set_gpr(2, 0u);
    });
    thread(0xBA6B92E2u, [](Runtime &r, AllegrexContext &c) { // sceKernelSysClock2USec
        std::uint64_t clock = 0u;
        if (r.memory().contains(c.gpr[4], 8u))
            clock = r.memory().load32(c.gpr[4]) | (static_cast<std::uint64_t>(r.memory().load32(c.gpr[4] + 4u)) << 32u);
        put(r, c.gpr[5], static_cast<std::uint32_t>(clock / 1000000u));
        put(r, c.gpr[6], static_cast<std::uint32_t>(clock % 1000000u));
        c.set_gpr(2, 0u);
    });
    thread(0x30FD48F0u, [&tm](Runtime &r, AllegrexContext &c) { // sceKernelPollEventFlag
        c.set_gpr(2, u(tm.poll_event_flag(r.memory(), s(c.gpr[4]), c.gpr[5], c.gpr[6], c.gpr[7])));
    });
    thread(0x3B183E26u, [&tm](Runtime &, AllegrexContext &c) { // sceKernelGetThreadExitStatus
        const auto *t = tm.get_thread(s(c.gpr[4]));
        using p3p3ds::hle::InternalThreadState;
        if (t == nullptr) c.set_gpr(2, u(p3p3ds::hle::SCE_KERNEL_ERROR_UNKNOWN_THID));
        else if (t->status != InternalThreadState::Dormant && t->status != InternalThreadState::Stopped)
            c.set_gpr(2, u(p3p3ds::hle::SCE_KERNEL_ERROR_NOT_DORMANT));
        else c.set_gpr(2, u(t->exit_status));
    });
    thread(0x0DDCD2C9u, [&tm](Runtime &, AllegrexContext &c) { c.set_gpr(2, u(ThreadManagerExtra::try_lock(tm, s(c.gpr[4]), s(c.gpr[5])))); });
    thread(0x8FFDF9A2u, [&tm](Runtime &r, AllegrexContext &c) { // sceKernelCancelSema
        c.set_gpr(2, u(ThreadManagerExtra::cancel_sema(tm, r, s(c.gpr[4]), s(c.gpr[5]), c.gpr[6])));
    });
    thread(0x616403BAu, [&tm](Runtime &r, AllegrexContext &c) { // sceKernelTerminateThread
        c.set_gpr(2, u(ThreadManagerExtra::terminate(tm, r, s(c.gpr[4]), false)));
    });
    thread(0x383F7BCCu, [&tm](Runtime &r, AllegrexContext &c) { // sceKernelTerminateDeleteThread
        c.set_gpr(2, u(ThreadManagerExtra::terminate(tm, r, s(c.gpr[4]), true)));
    });
    thread(0x809CE29Bu, [&tm](Runtime &r, AllegrexContext &c) { // sceKernelExitDeleteThread
        const auto uid = tm.current_thread_id();
        if (tm.exit_current_thread(s(c.gpr[4]), c, r) && tm.current_thread_id() != uid) (void)tm.delete_thread(uid);
    });
    // Dispatch suspension only has to keep the caller running, which is what
    // the interrupt flag already does for the scheduler.
    thread(0x3AD58B8Cu, [&kernel](Runtime &, AllegrexContext &c) {
        c.set_gpr(2, kernel.interrupts_enabled() ? 1u : 0u);
        kernel.set_interrupts_enabled(false);
    });
    thread(0x27E22EC2u, [&kernel](Runtime &, AllegrexContext &c) { kernel.set_interrupts_enabled(c.gpr[4] != 0u); c.set_gpr(2, 0u); });
    thread(0x94416130u, [&tm](Runtime &r, AllegrexContext &c) { // sceKernelGetThreadmanIdList
        const auto ids = ThreadManagerExtra::ids(tm, c.gpr[4]);
        const auto n = std::min<std::uint32_t>(static_cast<std::uint32_t>(ids.size()), c.gpr[6]);
        for (std::uint32_t i = 0; i < n; ++i) put(r, c.gpr[5] + 4u * i, u(ids[i]));
        put(r, c.gpr[7], static_cast<std::uint32_t>(ids.size()));
        c.set_gpr(2, n);
    });

    auto pools = std::make_shared<std::map<std::int32_t, Pool>>();
    thread(0x56C039B5u, [pools, &kernel](Runtime &r, AllegrexContext &c) { // sceKernelCreateVpl
        const auto block = kernel.sysmem().alloc_partition_memory(c.gpr[5], text(r, c.gpr[4], 31u), 0u, c.gpr[7], 0u);
        if (block >= 0) (*pools)[block] = Pool{block, kernel.sysmem().get_block_head_addr(block), c.gpr[7], {}};
        c.set_gpr(2, u(block));
    });
    thread(0x89B3D48Cu, [pools, &kernel](Runtime &, AllegrexContext &c) { // sceKernelDeleteVpl
        if (pools->erase(s(c.gpr[4])) == 0u) { c.set_gpr(2, 0x8002019Cu); return; }
        c.set_gpr(2, u(kernel.sysmem().free_partition_memory(s(c.gpr[4]))));
    });
    thread(0xBED27435u, [pools](Runtime &r, AllegrexContext &c) { // sceKernelAllocateVpl
        const auto it = pools->find(s(c.gpr[4]));
        if (it == pools->end()) { c.set_gpr(2, 0x8002019Cu); return; }
        const auto address = it->second.allocate(c.gpr[5]);
        if (address == 0u) { log("[HLE] variable pool full"); c.set_gpr(2, 0x80020190u); return; }
        put(r, c.gpr[6], address);
        c.set_gpr(2, 0u);
    });
    thread(0xB736E9FFu, [pools](Runtime &, AllegrexContext &c) { // sceKernelFreeVpl
        const auto it = pools->find(s(c.gpr[4]));
        if (it == pools->end()) { c.set_gpr(2, 0x8002019Cu); return; }
        c.set_gpr(2, it->second.used.erase(c.gpr[5] - it->second.base) != 0u ? 0u : 0x800201B6u);
    });

    rt.register_hle("sceSuspendForUser", 0xEADB1BD7u, ok); // PowerLock
    rt.register_hle("sceSuspendForUser", 0x3AEE7261u, ok); // PowerUnlock
    // The game puts one of its arenas in the volatile 4 MiB and spins until the
    // lock gives it the address (MSAE motorstorm_hle.cpp).
    auto locked = std::make_shared<bool>(false);
    rt.register_hle("sceSuspendForUser", 0x3E0271D3u, [locked](Runtime &r, AllegrexContext &c) {
        if (c.gpr[4] != 0u) { c.set_gpr(2, 0x80000107u); return; }
        if (*locked) { c.set_gpr(2, 0x802B0200u); return; }
        put(r, c.gpr[5], kVolatileBase);
        put(r, c.gpr[6], kVolatileSize);
        *locked = true;
        c.set_gpr(2, 0u);
    });
    rt.register_hle("sceSuspendForUser", 0xA569E425u, [locked](Runtime &, AllegrexContext &c) { *locked = false; c.set_gpr(2, 0u); });

    for (const auto nid : {0xCA04A2B9u, 0xD61E6961u, 0xFB8E22ECu}) rt.register_hle("InterruptManager", nid, ok);

    // The game's own psmf.prx is encrypted; a failed load makes it go on without movies.
    rt.register_hle("ModuleMgrForUser", 0x977DE386u, [](Runtime &r, AllegrexContext &c) {
        log("[MODULE] not loaded: " + text(r, c.gpr[4]));
        c.set_gpr(2, 0x80020148u);
    });
    rt.register_hle("ModuleMgrForUser", 0x50F0C1ECu, [](Runtime &, AllegrexContext &c) { c.set_gpr(2, 0x8002012Eu); });
    rt.register_hle("ModuleMgrForUser", 0xD1FF982Au, [](Runtime &, AllegrexContext &c) { c.set_gpr(2, 0x8002012Eu); });
    rt.register_hle("ModuleMgrForUser", 0x2E0911AAu, [](Runtime &, AllegrexContext &c) { c.set_gpr(2, 0x8002012Eu); });
    rt.register_hle("ModuleMgrForUser", 0xF0A26395u, [](Runtime &, AllegrexContext &c) { c.set_gpr(2, 1u); });
    rt.register_hle("LoadExecForUser", 0x05572A5Fu, [](Runtime &r, AllegrexContext &) { r.stop("The game asked to exit"); });
    rt.register_hle("sceUtility", 0xE49BFE92u, ok); // UnloadModule
    rt.register_hle("sceCtrl", 0x6A2774F3u, ok);    // SetSamplingCycle
}

void install_devices(Runtime &rt, KernelState &kernel) {
    // The end of a movie silences and releases the sound channel its own thread
    // had taken over. A movie that never started did not take it: the channel is
    // still the game's, and the two calls from there must leave it alone.
    rt.register_hle("sceAudio", 0x43196845u, [&kernel](Runtime &, AllegrexContext &c) { // Output2Release
        c.set_gpr(2, c.gpr[31] == 0x0893CB80u ? 0x80268002u : kernel.audio().src_release(kernel.threads().now()));
    });
    rt.register_hle("sceAudio", 0x2D53F36Eu, [&kernel](Runtime &r, AllegrexContext &c) { // Output2OutputBlocking, as in P3P3DS
        using p3p3ds::hle::AudioState;
        auto &audio = kernel.audio();
        auto &threads = kernel.threads();
        const auto &channel = audio.channel_state(AudioState::kSrcChannel);
        if (c.gpr[31] == 0x0893CB78u) { c.set_gpr(2, 0u); return; }
        if (c.gpr[4] > 0xFFFFFu) { c.set_gpr(2, 0x8026000Bu); return; }
        if (!channel.reserved) { c.set_gpr(2, 0x80260008u); return; }
        const auto volume = static_cast<std::int32_t>(std::min<std::uint32_t>(c.gpr[4], 0xFFFFu));
        const auto result = audio.output(AudioState::kSrcChannel, volume, volume, c.gpr[5], threads.now(), &r.memory());
        if (result == 0x80260002u) { // busy: again when the slot is free
            p3p3ds::hle::WaitInfo wait{p3p3ds::hle::WaitType::Audio, static_cast<std::int32_t>(AudioState::kSrcChannel), channel.slot_free_at};
            wait.retry = true;
            threads.block_current(r, c, wait);
            return;
        }
        c.set_gpr(2, result);
    });
    auto &tm = kernel.threads();
    // The disc is always ready once activated; the CB forms still let callbacks run.
    const auto umd_wait = [&tm](bool callbacks) {
        return [&tm, callbacks](Runtime &r, AllegrexContext &c) {
            c.set_gpr(2, 0u);
            if (const auto result = tm.delay_current(r, c, 200u, callbacks)) c.set_gpr(2, u(*result));
        };
    };
    rt.register_hle("sceUmdUser", 0x8EF08FCEu, umd_wait(false));
    rt.register_hle("sceUmdUser", 0x4A9E5E29u, umd_wait(true));
    rt.register_hle("sceUmdUser", 0x56202973u, umd_wait(false));
    rt.register_hle("sceUmdUser", 0x6AF9B50Au, umd_wait(false));
    rt.register_hle("sceUmdUser", 0xBD2BDE07u, [](Runtime &, AllegrexContext &c) { c.set_gpr(2, 0u); });

    rt.register_hle("sceRtc", 0x3F7AD767u, [&tm](Runtime &r, AllegrexContext &c) { // sceRtcGetCurrentTick
        constexpr std::uint64_t kUnixEpoch = 62135596800000000ull; // us from year 1 to 1970
        static const std::uint64_t start = static_cast<std::uint64_t>(std::time(nullptr)) * 1000000u;
        const auto tick = kUnixEpoch + start + tm.now();
        put(r, c.gpr[4], static_cast<std::uint32_t>(tick));
        put(r, c.gpr[4] + 4u, static_cast<std::uint32_t>(tick >> 32u));
        c.set_gpr(2, 0u);
    });
    rt.register_hle("sceRtc", 0xE7C27D1Bu, [](Runtime &r, AllegrexContext &c) { // sceRtcGetCurrentClockLocalTime
        const std::time_t now = std::time(nullptr);
        const std::tm *t = std::localtime(&now);
        if (t != nullptr && r.memory().contains(c.gpr[4], 16u)) {
            const std::uint32_t fields[] = {static_cast<std::uint32_t>(t->tm_year + 1900), static_cast<std::uint32_t>(t->tm_mon + 1),
                static_cast<std::uint32_t>(t->tm_mday), static_cast<std::uint32_t>(t->tm_hour), static_cast<std::uint32_t>(t->tm_min),
                static_cast<std::uint32_t>(t->tm_sec)};
            for (std::uint32_t i = 0; i < 6u; ++i) r.memory().store16(c.gpr[4] + 2u * i, static_cast<std::uint16_t>(fields[i]));
            r.memory().store32(c.gpr[4] + 12u, 0u);
        }
        c.set_gpr(2, 0u);
    });

    // sceIoDevctl: a memory stick that is inserted, writable and has space
    // (MSAE: a zeroed reply makes the game refuse to save).
    rt.register_hle("IoFileMgrForUser", 0x54F5FB11u, [](Runtime &r, AllegrexContext &c) {
        const auto device = text(r, c.gpr[4], 32u);
        const auto command = c.gpr[5], arg = c.gpr[6], arg_size = c.gpr[7], out = c.gpr[8], out_size = c.gpr[9];
        c.set_gpr(2, 0u);
        if (command == 0x02025806u || command == 0x02425823u) { put(r, out, 1u); return; }
        if (command == 0x02425824u) { put(r, out, 0u); return; }
        if (command == 0x02425818u && arg_size >= 4u && r.memory().contains(arg, 4u)) {
            const auto info = r.memory().load32(arg);
            if (r.memory().contains(info, 20u)) {
                constexpr std::uint32_t kSector = 0x200u, kSectors = 64u, kClusters = 1024u * 1024u / 32u * 1024u / 1024u;
                for (std::uint32_t i = 0; i < 3u; ++i) r.memory().store32(info + 4u * i, kClusters);
                r.memory().store32(info + 12u, kSector);
                r.memory().store32(info + 16u, kSectors);
            }
            return;
        }
        if (out != 0u && out_size != 0u && r.memory().contains(out, out_size)) r.memory().zero(out, out_size);
        // 0x02415821/22 register and remove the insert callback: nothing ever changes here.
        (void)device;
    });
    for (const auto nid : {0x06A70004u, 0x779103A0u}) // Remove, Rename: nothing on the disc can be changed
        rt.register_hle("IoFileMgrForUser", nid, [](Runtime &, AllegrexContext &c) { c.set_gpr(2, 0x80010002u); });
}

// Neither movies nor the network exist here. Both report a failed start, which
// is the path the game already has for them.
void install_absent(Runtime &rt) {
    const auto value = [&rt](const char *library, std::uint32_t nid, std::uint32_t result) {
        rt.register_hle(library, nid, [result](Runtime &, AllegrexContext &c) { c.set_gpr(2, result); });
    };
    // As MSAE's build without a decoder: everything after the failed start
    // succeeds and every packet is taken, so the movie thread runs to its end.
    for (const auto nid : {0x13407F13u, 0x167AFD9Eu, 0x211A057Cu, 0x21FF80E4u, 0x31BD0272u, 0x37295ED8u, 0x42560F23u, 0x4571CC64u,
                           0x591A4AA2u, 0x606A4649u, 0x611E9E11u, 0x67179B1Bu, 0x707B7629u, 0x800C44DFu, 0x874624D6u, 0x8C1E027Du,
                           0xA11C7026u, 0xA780CF7Eu, 0xC02CF6B5u, 0xCEB870B1u, 0xE1CE83A7u, 0xF0EB1125u, 0xF8DCB679u, 0xFE246728u})
        value("sceMpeg", nid, 0u);
    value("sceMpeg", 0xB5F6DC87u, 1024u); // RingbufferAvailableSize
    rt.register_hle("sceMpeg", 0xB240A59Eu, [](Runtime &, AllegrexContext &c) { c.set_gpr(2, c.gpr[5]); });
    rt.register_hle("sceMpeg", 0xD7A29F46u, [](Runtime &, AllegrexContext &c) { c.set_gpr(2, s(c.gpr[4]) > 0 ? c.gpr[4] * 2152u : 0u); });
    // sceMpegInit. The game raises its "loading" flag just before and has no
    // path that lowers it when the start fails: it would wait for ever.
    // end_failed_movie() then finishes the scene that asked for the movie.
    rt.register_hle("sceMpeg", 0x682A619Bu, [](Runtime &r, AllegrexContext &c) {
        r.memory().store8(kMovieLoading, 0u);
        c.set_gpr(2, 0x80618001u);
    });
    value("sceMpeg", 0xD8C5F121u, 0x80618001u); // Create
    value("sceMpeg", 0xC132E22Fu, 0x10000u);    // QueryMemSize
    value("sceNet", 0x39AF39A6u, 0x80410001u);  // Init
    auto dialog = std::make_shared<std::uint32_t>(0u);
    rt.register_hle("sceUtility", 0x4DB1E739u, [dialog](Runtime &r, AllegrexContext &c) { // NetconfInitStart
        if (r.memory().contains(c.gpr[4] + 28u, 4u)) r.memory().store32(c.gpr[4] + 28u, 0x80110001u);
        *dialog = 3u; // finished at once
        c.set_gpr(2, 0u);
    });
    rt.register_hle("sceUtility", 0x6332AA39u, [dialog](Runtime &, AllegrexContext &c) { // NetconfGetStatus
        c.set_gpr(2, *dialog);
        if (*dialog == 4u) *dialog = 0u;
    });
    rt.register_hle("sceUtility", 0xF88155F6u, [dialog](Runtime &, AllegrexContext &c) { *dialog = 4u; c.set_gpr(2, 0u); });
    value("sceUtility", 0x91E70E35u, 0u);
    for (const auto &[library, nid] : std::initializer_list<std::pair<const char *, std::uint32_t>>{
             {"sceNet", 0x281928A9u}, {"sceNetApctl", 0x24FE91A1u}, {"sceNetApctl", 0xB3EDD0ECu}, {"sceNetApctl", 0x5963991Bu},
             {"sceNetAdhocctl", 0x34401D65u}, {"sceNetAdhocctl", 0x9D689E13u}, {"sceNetAdhocctl", 0x6402490Bu}})
        value(library, nid, 0u);
    // MSAE motorstorm_hle.cpp: licensee keys are accepted, there is no extra content.
    value("scePspNpDrm_user", 0xA1336091u, 0u);
}

} // namespace

void install(Runtime &rt, KernelState &kernel, const Imports &imports) {
    for (const auto &[library, nid, stub] : imports) {
        auto seen = std::make_shared<bool>(false);
        rt.register_hle(library, nid, [library = library, nid = nid, seen](Runtime &r, AllegrexContext &c) {
            if (!*seen) {
                *seen = true;
                char line[160];
                std::snprintf(line, sizeof line, "[HLE] no implementation: %s 0x%08X (%s) args %08X %08X %08X from %08X", library.c_str(),
                              static_cast<unsigned>(nid), r.nids().resolve(library, nid).value_or("?").c_str(), static_cast<unsigned>(c.gpr[4]),
                              static_cast<unsigned>(c.gpr[5]), static_cast<unsigned>(c.gpr[6]), static_cast<unsigned>(c.gpr[31]));
                log(line);
            }
            c.set_gpr(2, 0x80000004u);
        });
    }
    p3p3ds::hle::register_all_hle_modules(rt, kernel);
    install_kernel(rt, kernel);
    install_devices(rt, kernel);
    install_absent(rt);
    install_atrac(rt);
}

void on_vblank(Runtime &rt) {
    auto &m = rt.memory();
    const auto scene = m.load32(kSceneObject);
    if (scene < kBase || scene >= 0x0A000000u) return;
    // Boot flow (MSAE's motorstorm_intro.hpp): from InitializeFonts straight to
    // Finished, past the notices and logos.
    // Boot.stf states: 7 warning, 4 memory stick notice (loads the settings),
    // 1 presents, 2 logo movie, 3 copyright, 5 intro movie, 6 leave.
    if (skip_intro && m.load32(kScene) == kBootScene) {
        const auto state = m.load32(scene + 56u), next = m.load32(scene + 60u);
        const std::uint32_t want = state == 7u ? 4u : state == 1u || state == 2u || state == 3u || state == 5u ? 6u : 0u;
        if (want != 0u && next != want) {
            m.store32(scene + 60u, want);
            m.store8(scene + 86u, 0u);
            m.store8(scene + 87u, 0u);
        }
    }
    // A movie that could not start: the scene holds its entry and waits for the
    // last picture. "Done" makes it take its normal way out.
    if (m.load8(kMoviePlaying) != 0u && m.load8(kMovieLoading) == 0u && m.load32(scene + 164u) != 0u && m.load8(scene + 172u) == 0u) {
        m.store32(kMovieSound, 0xFFFFFFFFu); // as for a movie without sound
        m.store8(scene + 172u, 1u);
        log("[MOVIE] skipped");
    }
}

std::uint32_t boot_buttons(Runtime &rt, std::uint64_t vblank) {
    auto &m = rt.memory();
    const auto scene = m.load32(kSceneObject);
    if (!skip_intro || m.load32(kScene) != kBootScene || scene < kBase || scene >= 0x0A000000u) return 0u;
    return m.load32(scene + 56u) == 4u && (vblank / 6u) % 2u == 0u ? 0x4000u : 0u; // Cross on the notice
}

} // namespace motorstorm
