// MotorStorm: Arctic Edge on the New Nintendo 3DS.
//
// Core 0 runs the game's code; core 2 the display lists, the PICA200 and the
// sound output. The user's own disc image is read from sdmc:/arctic-edge/*.iso
// and saves go to sdmc:/arctic-edge/ms0. After P3P3DS's platform/3ds/main.cpp.
//
// Test files in sdmc:/arctic-edge: test.steps (input, see steps.hpp),
// test-hang.txt (a kind of draw, hex: pretend that the GPU stops at it),
// test.txt "<dump every N vblanks> <from> <stop at vblank> <log the draws of two vblanks from>".
#include "fault.hpp"
#include "motorstorm.hpp"
#include "steps.hpp"

#include "gpu_renderer.hpp"
#include "ndsp_audio.hpp"
#include "p3p3ds/ge/async_renderer.hpp"
#include "p3p3ds/hle/hle_modules.hpp"
#include "p3p3ds/interpreter.hpp"
#include "p3p3ds/kernel_state.hpp"
#include "p3p3ds/profile.hpp"
#include "p3p3ds/vfs.hpp"
#include "psprecomp/elf32.hpp"

#include <3ds.h>
#include <malloc.h>
#include <sys/stat.h>

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace psprecomp { void register_generated_functions(Runtime &); }
namespace p3p3ds::hle { extern std::atomic<unsigned long> g_draw_limit; }

extern "C" {
extern char *fake_heap_start, *fake_heap_end;
extern u32 __ctru_heap, __ctru_heap_size;
u32 __stacksize__ = 1024u * 1024u;
u32 __ctru_linear_heap_size = 26u * 1024u * 1024u;
static constexpr u32 kFullMemory = 124u << 20;
static u32 g_memory_before;
static Result g_memory_result;
void __real___system_allocateHeaps(void);
// The heap starts at 0x08000000, where the PSP has its memory: its first 32 MB
// are the game's, at the same addresses, and malloc gets the rest.
void __wrap___system_allocateHeaps(void) {
    // The New 3DS always has 124 MB for programs, but the custom firmware's launcher lowers a limit
    // for some and leaves it there for the next one (Luma3DS, pm/source/launch.c). Raise it again.
    g_memory_before = osGetMemRegionSize(MEMREGION_APPLICATION);
    if (g_memory_before < kFullMemory && osGetApplicationMemType() == 6) {
        Handle limit = 0;
        g_memory_result = svcGetResourceLimit(&limit, CUR_PROCESS_HANDLE);
        if (R_SUCCEEDED(g_memory_result)) {
            const ResourceLimitType name = RESLIMIT_COMMIT;
            const s64 value = static_cast<s64>(kFullMemory) << 32 | kFullMemory; // high word: what the system reports
            g_memory_result = svcSetResourceLimitValues(limit, &name, &value, 1);
            svcCloseHandle(limit);
        }
    }
    if (osGetMemRegionSize(MEMREGION_APPLICATION) < (120u << 20)) __ctru_linear_heap_size = 8u << 20; // main says so
    __real___system_allocateHeaps();
    if (__ctru_heap != 0x08000000u || __ctru_heap_size < 0x02200000u) return;
    fake_heap_start = reinterpret_cast<char *>(0x0A000000u);
}
}

#ifdef SAMPLE
volatile std::uint32_t g_block;
extern "C" volatile std::uint32_t psp_host_phase;
#endif

namespace {
constexpr const char *kBase = "sdmc:/arctic-edge";
constexpr double kTicksPerUs = SYSCLOCK_ARM11 / 1e6;

FILE *g_log;
LightLock g_say_lock;
void say(const char *format, ...) {
    char line[512];
    va_list args;
    va_start(args, format);
    std::vsnprintf(line, sizeof line, format, args);
    va_end(args);
    // Several threads report; after a freeze the lock may never come back.
    int tries = 0;
    while (LightLock_TryLock(&g_say_lock) != 0 && ++tries < 100) svcSleepThread(5000000);
    std::fputs(line, stdout);
    if (g_log != nullptr) { std::fputs(line, g_log); std::fflush(g_log); }
    if (tries < 100) LightLock_Unlock(&g_say_lock);
}

double ms(u64 ticks) { return static_cast<double>(ticks) / kTicksPerUs / 1000.0; }

void wait_exit() {
    say("\nPress START to exit.\n");
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        gspWaitForVBlank();
    }
}

// ---- Full memory -------------------------------------------------------------
bool enough_memory() { return __ctru_heap == 0x08000000u && osGetMemRegionSize(MEMREGION_APPLICATION) >= (120u << 20); }

// At once and by the kernel, as Luma3DS does after a crash: the system's own restart needs the
// graphics and stays black when those have stopped.
[[noreturn]] void restart_console() {
    if (g_log != nullptr) std::fclose(g_log), g_log = nullptr;
    svcSleepThread(500000000); // the SD card
    svcKernelSetState(7);
    for (;;) svcSleepThread(100000000);
}

void no_memory() {
    say("Only %lu MB of memory (type %d, %08lX).\nPlease take a photo of this.\nSTART closes the program.\n", static_cast<unsigned long>(osGetMemRegionSize(MEMREGION_APPLICATION) >> 20),
        osGetApplicationMemType(), static_cast<unsigned long>(g_memory_result));
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) return;
        gspWaitForVBlank();
    }
}

// ---- Threads on core 2 ------------------------------------------------------
struct Worker {
    Thread thread{};
    LightEvent wake;
    bool start(void (*entry)(void *), void *arg, int lower, int core = 2) {
        s32 priority = 0x30;
        svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
        LightEvent_Init(&wake, RESET_ONESHOT);
        thread = threadCreate(entry, arg, 64u << 10, std::min<s32>(priority + lower, 0x3F), core, false);
        return thread != nullptr;
    }
    void join() {
        if (thread == nullptr) return;
        threadJoin(thread, U64_MAX);
        threadFree(thread);
        thread = nullptr;
    }
};
Worker g_gpu_worker, g_file_worker, g_sound_thread;
int g_sound_core;
p3p3ds::HostWorker g_sound_worker; // mixes and decodes ahead, before the graphics on the same core
std::atomic<int> g_waiting; // new pictures posted and not yet drawn
u64 ticks() noexcept { return svcGetSystemTick(); }
#ifdef SAMPLE // tests, with the blocks marked in the game code: what runs on core 0, every 250 us
std::vector<std::uint32_t> g_samples;
std::atomic<bool> g_sampling, g_sample_end;
volatile std::uint32_t g_asleep;
void sampler(void *) {
    while (!g_sample_end) {
        svcSleepThread(250000);
        if (!g_sampling || g_samples.size() + 2u > g_samples.capacity()) continue;
        g_samples.push_back(std::uint32_t(::g_block));
        g_samples.push_back(g_asleep ? 2u : std::uint32_t(::psp_host_phase));
    }
}
#endif

// ---- Clock ------------------------------------------------------------------
// The game's clock follows real time: ahead of it, the game sleeps; behind it
// (a slow frame), the clock moves on so that the sound thread stays fed.
struct Pace {
    u64 start{};
    double offset_us{}; // real time minus the game's
    bool running{};
    double wall_us() const { return static_cast<double>(svcGetSystemTick() - start) / kTicksPerUs; }
} g_pace;
std::uint64_t clock_floor(void *) {
    if (!g_pace.running) return 0u;
    const double floor = g_pace.wall_us() - g_pace.offset_us - 33000.0;
    return floor > 0.0 ? static_cast<std::uint64_t>(floor) : 0u;
}

// ---- Buttons ----------------------------------------------------------------
class Pad final : public p3p3ds::input::InputSource {
public:
    std::shared_ptr<motorstorm::Steps> steps; // tests
    psprecomp::Runtime *rt{};
    void poll(std::uint64_t vblank, bool muted) { // muted: the buttons belong to a window of the port
        using namespace p3p3ds::input::button;
        static constexpr std::pair<u32, std::uint32_t> kMap[] = {
            {KEY_DUP, Up}, {KEY_DDOWN, Down}, {KEY_DLEFT, Left}, {KEY_DRIGHT, Right}, {KEY_START, Start}, {KEY_SELECT, Select},
            {KEY_L, LTrigger}, {KEY_ZL, LTrigger}, {KEY_R, RTrigger}, {KEY_ZR, RTrigger},
            {KEY_A, Cross}, {KEY_B, Circle}, {KEY_Y, Square}, {KEY_X, Triangle},
        };
        hidScanInput();
        const u32 held = hidKeysHeld();
        pad_ = {};
        for (const auto &[from, to] : kMap) if (held & from) pad_.buttons |= to;
        circlePosition c;
        hidCircleRead(&c); // about -156..156
        const auto axis = [](int v) { return static_cast<std::uint8_t>(std::clamp(128 + v * 127 / 150, 0, 255)); };
        if (std::abs(c.dx) > 12 || std::abs(c.dy) > 12) pad_.analog_x = axis(c.dx), pad_.analog_y = axis(-c.dy);
        if (muted) pad_ = {};
        if (steps) pad_ = steps->sample(vblank);
        else pad_.buttons |= motorstorm::boot_buttons(*rt, vblank);
    }
    p3p3ds::input::PadState sample(std::uint64_t) override { return pad_; }

private:
    p3p3ds::input::PadState pad_;
};

// The PSP's own "choose a slot" window for saving, loading and deleting: a list
// on the bottom screen. A chooses, B cancels. The game waits meanwhile.
class SlotList {
public:
    bool open() const { return open_; }
    void step(p3p3ds::hle::SavedataUtility &saves, bool scripted) {
        const auto *d = saves.pending_dialog();
        if (d == nullptr) { open_ = false; return; }
        using Kind = p3p3ds::hle::SavedataDialog::Kind;
        const int n = static_cast<int>(d->slots.size());
        const auto usable = [&](int i) { return d->kind == Kind::Save || d->slots[static_cast<std::size_t>(i)].exists; };
        const u32 down = open_ ? hidKeysDown() : 0u;
        const bool first = !open_;
        if (first) {
            open_ = true;
            at_ = std::clamp(d->focus, 0, std::max(n - 1, 0));
            for (int i = 0; i < n && !usable(at_); ++i) at_ = (at_ + 1) % n;
        }
        if (scripted || n == 0) { saves.resolve(n == 0 ? -1 : at_); open_ = false; return; }
        if (down & KEY_DOWN) at_ = (at_ + 1) % n;
        if (down & KEY_UP) at_ = (at_ + n - 1) % n;
        if ((down & KEY_A) && usable(at_)) { finish(saves, at_); return; }
        if (down & KEY_B) { finish(saves, -1); return; }
        if (!first && down == 0u) return;
        std::printf("\x1b[2J\x1b[2;2H%s\n\n", d->kind == Kind::Load ? "LOAD: choose a slot" : d->kind == Kind::Save ? "SAVE: choose a slot" : "DELETE: choose a slot");
        for (int i = 0; i < n; ++i) {
            const auto &s = d->slots[static_cast<std::size_t>(i)];
            std::printf(" %c %d  %.32s\n", i == at_ ? '>' : ' ', i + 1, s.exists ? (s.savedata_title.empty() ? s.name : s.savedata_title).c_str() : "(empty)");
        }
        std::printf("\n A: %s   B: cancel\n", d->kind == Kind::Load ? "load" : d->kind == Kind::Save ? "save here" : "delete");
    }

private:
    void finish(p3p3ds::hle::SavedataUtility &saves, int slot) { saves.resolve(slot); open_ = false; std::printf("\x1b[2J"); }
    bool open_{};
    int at_{};
};

void write_bmp(const std::string &path, const std::vector<std::uint8_t> &rgb, u32 w, u32 h) {
    std::vector<std::uint8_t> out(54u + w * h * 3u);
    const auto put = [&](u32 at, u32 v) { std::memcpy(out.data() + at, &v, 4u); };
    out[0] = 'B', out[1] = 'M';
    put(2, static_cast<u32>(out.size())), put(10, 54u), put(14, 40u), put(18, w), put(22, h), put(26, 1u | (24u << 16));
    for (u32 y = 0; y < h; ++y)
        for (u32 x = 0; x < w; ++x)
            for (u32 k = 0; k < 3u; ++k) out[54u + ((h - 1u - y) * w + x) * 3u + k] = rgb[(y * w + x) * 3u + 2u - k];
    if (FILE *f = std::fopen(path.c_str(), "wb")) { std::fwrite(out.data(), 1, out.size(), f); std::fclose(f); }
}

std::string find_iso() {
    std::error_code ec;
    for (const auto &e : std::filesystem::directory_iterator(kBase, ec)) {
        auto ending = e.path().extension().string();
        std::transform(ending.begin(), ending.end(), ending.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (ending == ".iso" && !e.path().filename().string().starts_with("._")) return e.path().string();
    }
    return {};
}

std::string read_text(const std::string &path) {
    std::string text;
    if (FILE *f = std::fopen(path.c_str(), "rb")) {
        char part[512];
        while (const auto n = std::fread(part, 1, sizeof part, f)) text.append(part, n);
        std::fclose(f);
    }
    return text;
}

// ---- Freezes ------------------------------------------------------------------
// Only after a freeze: the build, then one line each. 00000000: the first draw of every kind runs alone,
// which costs time; FFFFFFFF: every draw does, for one start; else a kind that stopped the GPU.
constexpr const char *kSkips = "sdmc:/arctic-edge/skip.txt";
constexpr const char *kBuild = __DATE__ " " __TIME__;
std::atomic<std::uint32_t> g_moves; // vblanks of the game
std::atomic<bool> g_frozen, g_watching;

void wait_restart() {
    for (;;) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) restart_console();
        svcSleepThread(50000000);
    }
}

using namespace p3p3ds;
void gpu_stopped(std::uint32_t kind, const char *draw) {
    g_frozen = true;
    if (FILE *f = std::fopen(kSkips, "a")) { std::fprintf(f, "%08lX\n", static_cast<unsigned long>(kind != 0u ? kind : ~0u)); std::fclose(f); }
    say("\nGRAPHICS STOPPED at %08lX\n%s\n\nPlease take a photo of this.\nSTART restarts the console, or hold POWER. %s\n", static_cast<unsigned long>(kind), draw,
        kind != 0u ? "The next\ntime this kind of draw is left out." : "The next\ntime every draw is checked (slow).");
    wait_restart();
}

struct Watched { n3ds::GpuRenderer *gpu; ge::AsyncRenderer *async; psprecomp::Runtime *rt; KernelState *kernel; };
void watch_freeze(void *arg) {
    const auto &w = *static_cast<Watched *>(arg);
    std::uint32_t seen = 0, still = 0;
    while (g_watching) {
        svcSleepThread(500000000);
        const auto now = g_moves.load();
        still = now == seen && aptIsActive() ? still + 1u : 0u;
        seen = now;
        if (still < 40u || g_frozen) continue; // loading a track may take several seconds
        if (FILE *f = std::fopen(kSkips, "a")) { std::fputs("00000000\n", f); std::fclose(f); }
        static char text[512];
        w.gpu->describe(text, sizeof text);
        say("\nFROZEN for 20 s at vblank %lu\npc %08lX ra %08lX thread %d faults %lu/%lu\nrecords %llu waiting %d\n%s\n\nPlease take a photo of this.\nSTART restarts the console, or hold POWER.\n",
            static_cast<unsigned long>(now), static_cast<unsigned long>(w.rt->cpu().pc), static_cast<unsigned long>(w.rt->cpu().gpr[31]), w.kernel->threads().current_thread_id(),
            static_cast<unsigned long>(motorstorm::fault::count), static_cast<unsigned long>(motorstorm::fault::unknown),
            static_cast<unsigned long long>(w.async->records()), g_waiting.load(), text);
        while (g_moves == now && !g_frozen) {
            hidScanInput();
            if (hidKeysDown() & KEY_START) restart_console();
            svcSleepThread(50000000);
        }
        if (g_moves != now) say("Running again\n");
        still = 0;
    }
}

void run_game() {
    using namespace p3p3ds;
    const std::string iso = find_iso();
    if (iso.empty()) {
        say("No .iso found.\nCopy your MotorStorm: Arctic Edge\n(UCUS-98743) image to\n%s/\n", kBase);
        return;
    }
    auto rt_owner = std::make_unique<psprecomp::Runtime>();
    auto kernel_owner = std::make_unique<KernelState>();
    auto &rt = *rt_owner;
    auto &kernel = *kernel_owner;
    motorstorm::log = [](const std::string &line) { say("%s\n", line.c_str()); };
    motorstorm::skip_intro = true;

    std::uint32_t entry{};
    {
        const auto elf = psprecomp::Elf32Image::from_file("romfs:/eboot.bin");
        entry = elf.runtime_entry();
        (void)elf.load_and_relocate(rt.memory());
        const auto module = elf.find_module_info(rt.memory());
        if (!module) throw std::runtime_error("eboot.bin has no module information");
        constexpr std::uint32_t kStackTop = 0x0A000000u, sp = kStackTop - 0x100u;
        rt.memory().zero(kStackTop - 0x10000u, 0x10000u);
        rt.cpu().gpr[28] = module->gp, rt.cpu().gpr[29] = sp, rt.cpu().gpr[26] = sp;
        rt.cpu().gpr[31] = hle::ThreadManager::kThreadReturnSentinel;
        psprecomp::register_generated_functions(rt);
        kernel.umd().set_medium_present(true);
        kernel.io().mount("disc0:", std::make_shared<vfs::IsoFileSystem>(iso));
        const std::string ms0 = std::string(kBase) + "/ms0";
        std::error_code ec;
        std::filesystem::create_directories(ms0 + "/PSP/SAVEDATA", ec);
        kernel.io().mount("ms0:", std::make_shared<vfs::HostFileSystem>(ms0), true);
        kernel.savedata().root = ms0 + "/PSP/SAVEDATA";
        kernel.threads().init_root_thread("root", entry, sp, module->gp);
        std::set<std::uint32_t> stubs;
        motorstorm::Imports imports;
        for (const auto &import : elf.scan_imports(rt.memory(), *module)) {
            stubs.insert(import.stub_address);
            imports.emplace_back(import.library, import.nid, import.stub_address);
        }
        kernel.modules().set_host_imports(imports);
        kernel.threads().set_import_stubs(std::move(stubs));
        motorstorm::install(rt, kernel, imports);
    }
    static Interpreter interpreter;
    install_interpreter_fallback(&interpreter);
    motorstorm::fault::install(rt);
    const auto wrong = motorstorm::fault::self_test();
    say("fault handler: %s\n", wrong.empty() ? "ok" : wrong.c_str());

    auto pad = std::make_shared<Pad>();
    pad->rt = &rt;
    kernel.input().source = pad;
    if (const auto text = read_text(std::string(kBase) + "/test.steps"); !text.empty()) pad->steps = std::make_shared<motorstorm::Steps>(rt, text);
    unsigned dump_every = 0, dump_from = 0, stop_at = 0, draws_at = 0;
    std::sscanf(read_text(std::string(kBase) + "/test.txt").c_str(), "%u %u %u %u", &dump_every, &dump_from, &stop_at, &draws_at);

    host_profile().clock = ticks;
    host_profile().ns_per_unit = 1e9 / SYSCLOCK_ARM11;
    host_profile().time_draws = false;
    auto gpu_owner = std::make_unique<n3ds::GpuRenderer>();
    auto *gpu = gpu_owner.get();
    gpu->set_draw_timing(false);
    gpu->set_vertex_options(false, true);
    gpu->set_direct(true);
    gpu->set_native(true);
    gpu->set_viewport_clip(1);
    // The half-size picture the game measures for its automatic exposure (08829070).
    gpu->set_sampled_target({.address = 0x0417C000u, .width = 256u, .height = 128u, .x0 = 20u, .dx = 40u, .y0 = 10u, .dy = 20u});
    bool overlap = true;
    {
        std::istringstream in(read_text(kSkips));
        std::string line;
        if (std::getline(in, line) && line == kBuild) {
            std::string kept = line + "\n";
            bool every = false, watch = false;
            while (std::getline(in, line)) {
                const auto kind = static_cast<std::uint32_t>(std::strtoul(line.c_str(), nullptr, 16));
                watch = true;
                if (kind == 0u) kept = kept.find("00000000") == std::string::npos ? kept + "00000000\n" : kept;
                else if (kind != ~0u) gpu->skip_kind(kind), kept += line + "\n", say("Left out: draws of kind %s\n", line.c_str());
                else every = true;
            }
            overlap = !watch; // the checks need one frame at a time
            if (watch) gpu->set_watch(gpu_stopped), say("After a freeze: checks new kinds of draw\n");
            if (every) { // for this start only: far too slow to play with
                gpu->watch_all();
                say("Slow this time: checks every draw\n");
                if (FILE *f = std::fopen(kSkips, "w")) { std::fputs(kept.c_str(), f); std::fclose(f); }
            }
        } else if (FILE *f = std::fopen(kSkips, "w")) { std::fprintf(f, "%s\n", kBuild); std::fclose(f); }
        gpu->pretend_hung(static_cast<std::uint32_t>(std::strtoul(read_text(std::string(kBase) + "/test-hang.txt").c_str(), nullptr, 16)));
        if (!read_text(std::string(kBase) + "/test-hang.txt").empty()) gpu->set_watch(gpu_stopped);
        if (dump_every != 0u) gpu->set_watch_log([](std::uint32_t kind) { say("[KIND] %08lX\n", static_cast<unsigned long>(kind)); });
    }
    if (dump_every != 0u && read_text(std::string(kBase) + "/test-serial.txt") == "1") overlap = false;
    // The next frame is built while the GPU still draws the last one. One after the other they
    // took 17 + 21 ms on the console, more than the 33 ms of a frame.
    gpu->set_split(overlap);
    gpu->set_pipeline(overlap);
    say("Frames overlap: %s\n", overlap && gpu->pipeline_requested() ? "yes" : "no");
    ge::WorkerHooks hooks;
    hooks.start = [](void (*f)(void *), void *arg) { return g_gpu_worker.start(f, arg, 0); };
    hooks.join = [] { g_gpu_worker.join(); };
    hooks.pause = [] { svcSleepThread(20000); };
    hooks.clock = ticks;
    LightEvent_Init(&g_gpu_worker.wake, RESET_ONESHOT);
    hooks.sleep = [] { LightEvent_WaitTimeout(&g_gpu_worker.wake, 1000000); };
    hooks.wake = [] { LightEvent_Signal(&g_gpu_worker.wake); };
    auto async_owner = std::make_unique<ge::AsyncRenderer>(std::move(gpu_owner), 1536u << 10, std::move(hooks));
    auto *async = async_owner.get();
    // In a race the game builds the next list in its second buffer; of all a frame reads it changes
    // only two texture offsets before the next list. Waiting left the graphics core without work
    // for half of every frame. Elsewhere memory is loaded and freed, so there it waits.
    if (read_text(std::string(kBase) + "/test-serial.txt").empty())
        kernel.ge().sync_at_enqueue = [](psprecomp::Runtime &r) { const auto s = r.memory().load32(motorstorm::kScene); return s == 0x08A76028u || s == 0x08A76044u || s == 0x08A76064u; }; // flight over the track, countdown, race
    if (async->threaded()) kernel.ge().run_lists_on(async);
    else say("ERROR no thread on core 2\n");
    kernel.ge().set_renderer(std::move(async_owner));
    // Before the system suspends the program the GPU must be idle. Hooks run
    // newest first, so this one comes before citro3d's.
    aptHookCookie suspend;
    std::pair<ge::AsyncRenderer *, n3ds::GpuRenderer *> drawing{async, gpu};
    aptHook(&suspend, [](APT_HookType hook, void *p) {
        if (hook != APTHOOK_ONSUSPEND && hook != APTHOOK_ONSLEEP) return;
        const auto &d = *static_cast<std::pair<ge::AsyncRenderer *, n3ds::GpuRenderer *> *>(p);
        d.first->drain();
        d.second->wait_idle();
    }, &drawing);
    HostWorkerHooks files;
    files.start = [](void (*f)(void *), void *arg) { return g_file_worker.start(f, arg, -1); }; // before the graphics: a busy race would keep the music from its data
    files.join = [] { g_file_worker.join(); };
    files.signal = [] { LightEvent_Signal(&g_file_worker.wake); };
    files.idle_wait = [] { LightEvent_Wait(&g_file_worker.wake); };
    files.retry_wait = [] { svcSleepThread(500000); };
    kernel.io().worker().start(std::move(files), ticks);
    kernel.io().set_fast_io(true);
    HostWorkerHooks audio;
    audio.start = [](void (*f)(void *), void *arg) { 
        // Core 1 belongs to the system, which lends a part of it; the graphics need all of core 2.
        g_sound_core = R_SUCCEEDED(APT_SetAppCpuTimeLimit(60)) && g_sound_thread.start(f, arg, -1, 1) ? 1 : 2;
        return g_sound_core == 1 || g_sound_thread.start(f, arg, -1);
    };
    audio.join = [] { g_sound_thread.join(); };
    audio.signal = [] { LightEvent_Signal(&g_sound_thread.wake); };
    audio.idle_wait = [] { LightEvent_Wait(&g_sound_thread.wake); };
    audio.retry_wait = [] { svcSleepThread(50000); };
    if (!g_sound_worker.start(std::move(audio), ticks)) say("ERROR no thread for sound\n");
    say("Sound on core %d\n", g_sound_core);
    kernel.sas().worker = motorstorm::sound_worker = &g_sound_worker;
    rt.memory().vram_write_observer = [async, gpu](std::uint32_t address, std::size_t bytes) { // one note per 64 KB block is enough
        static std::uint64_t last_records = ~0ull;
        static std::uint32_t last_block = ~0u;
        const std::uint32_t block = psprecomp::GuestMemory::canonical(address) >> 16;
        if (async->records() == last_records && block == last_block) return;
        async->post([gpu, address, bytes](ge::GeRenderer &) { gpu->note_cpu_write(address, bytes); });
        last_records = async->records();
        last_block = block;
    };

    auto sound = std::make_unique<n3ds::NdspAudioOutput>();
    if (sound->init(true)) {
        constexpr std::uint32_t kLagMs = 80; // late buffers join their stream instead of leaving a hole
        kernel.audio().set_catch_up(kLagMs * 1000u);
        sound->set_lag_frames(kLagMs * 44100u / 1000u);
        kernel.audio().set_sink([&](unsigned, std::uint64_t start, const std::vector<std::int16_t> &pcm) {
            sound->push(start, pcm, kernel.threads().now());
        });
    } else say("NO SOUND: sdmc:/3ds/dspfirm.cdc is missing.\n");
    kernel.threads().set_time_floor(&clock_floor, nullptr);

    const std::string frames = std::string(kBase) + "/frames";
    if (dump_every != 0u) { std::error_code ec; std::filesystem::create_directories(frames, ec); }
    std::uint64_t last_vblank = ~0ull, shown = 0;
    SlotList slots;
    std::vector<unsigned long> limits; // tests: limits.txt, how many draws of a frame picture 0, 1, 2 ... shows
    {
        std::istringstream in(read_text(std::string(kBase) + "/limits.txt"));
        for (unsigned long n; in >> n;) limits.push_back(n);
    }
    u32 scene = 0, last_address = 0, last_unknown = 0;
    std::uint64_t drawn = 0, drain_waited = 0, mixed = 0, gpu_waited = 0, gpu_drew = 0;
    u64 idle = 0, last_second = ticks(), last_tick = ticks(), longest = 0;
    g_pace.start = ticks();
    kernel.display().on_vblank = [&](const hle::DisplayFramebufInfo &fb) {
        const auto vblank = kernel.threads().vblank_count();
        if (vblank == last_vblank && fb.topaddr == last_address) return; // called for every wait, more than once per vblank
        last_vblank = vblank;
        ++g_moves;
        motorstorm::on_vblank(rt);
        pad->poll(vblank, slots.open());
        slots.step(kernel.savedata(), pad->steps != nullptr);
        if (const auto now = rt.memory().load32(motorstorm::kScene); now != scene) {
            scene = now;
            say("[SCENE] vblank %llu: %08lX\n", static_cast<unsigned long long>(vblank), static_cast<unsigned long>(now));
        }
        const double guest_us = static_cast<double>(kernel.threads().now());
        sound->advance(kernel.threads().now());
        if (!g_pace.running) g_pace.offset_us = g_pace.wall_us() - guest_us, g_pace.running = true;
        const double ahead = guest_us + g_pace.offset_us - g_pace.wall_us();
        if (ahead > 1000.0) {
            const u64 from = ticks();
#ifdef SAMPLE
            g_asleep = 1u;
#endif
            svcSleepThread(static_cast<s64>(ahead * 1000.0));
#ifdef SAMPLE
            g_asleep = 0u;
#endif
            idle += ticks() - from;
        } else if (ahead < -50000.0) g_pace.offset_us = g_pace.wall_us() - guest_us - 50000.0;
        if (!aptMainLoop()) { rt.stop("Closed by the system"); throw psprecomp::FrontierHalt{}; }
        if ((hidKeysHeld() & (KEY_START | KEY_SELECT)) == (KEY_START | KEY_SELECT)) { rt.stop("START+SELECT"); throw psprecomp::FrontierHalt{}; }
        const u64 now = ticks();
        // At most two pictures wait for the graphics, or the controls would lag.
        if (fb.topaddr != last_address && g_waiting.load() >= 2) async->drain();
        g_waiting.fetch_add(fb.topaddr != last_address);
        async->post([&rt, gpu, fb, n = fb.topaddr != last_address](ge::GeRenderer &) { gpu->present(rt.memory(), fb); g_waiting.fetch_sub(n); });
        if (fb.topaddr != last_address) {
            last_address = fb.topaddr;
            ++shown;
            longest = std::max(longest, now - last_tick);
            last_tick = now;
        }
        if (now - last_second >= SYSCLOCK_ARM11 * 2ull) {
            const double seconds = ms(now - last_second) / 1000.0;
            const auto busy = async->async_stats().busy.load(), waited = async->async_stats().drain_wait;
            const auto sounds = g_sound_worker.stats().busy.load();
            const auto &g = gpu->gpu_stats();
            const auto on_gpu = g.wait_ticks, gpu_busy = g.gpu_busy_ticks; // written by the worker: only shown
            const auto share = [&](std::uint64_t t) { return ms(t) / seconds / 10.0; };
            say("%6llu %4.1f fps, longest %4.0f ms\n  idle %2.0f%%, waited %2.0f%%, sound %2.0f%%\n  graphics %2.0f%% + %2.0f%% waiting, GPU %2.0f%%\n  music %lu, no data %lu\n  faults %lu, late sound %llu\n", static_cast<unsigned long long>(vblank),
                static_cast<double>(shown) / seconds, ms(longest), share(idle), share(waited - drain_waited), share(sounds - mixed), share(busy - drawn) - share(on_gpu - gpu_waited), share(on_gpu - gpu_waited), share(gpu_busy - gpu_drew), motorstorm::music_blocks, motorstorm::music_starved, static_cast<unsigned long>(motorstorm::fault::count),
                static_cast<unsigned long long>(sound->audible_underrun_count()));
            if (const auto out = sound->stats(); out.enabled)
                say("  sound out %llu, audible %llu, peak %lu, gaps %llu\n", out.submitted_buffers, out.nonzero_buffers, static_cast<unsigned long>(out.peak), out.underruns);
            else // Luma3DS makes the file itself; without it no homebrew has sound
                say("  NO SOUND, dspfirm.cdc is missing (%08lX):\n  hold L + Down, press SELECT; Miscellaneous\n  options, Dump DSP firmware; start again\n", static_cast<unsigned long>(out.init_result));
            if (dump_every != 0u) {
                const auto &gs = kernel.audio().gap_stats();
                say("   audio joined %llu (%llu ms), gaps %llu (%llu ms), max %llu ms; channels", gs.joined, gs.joined_us / 1000u, gs.gaps, gs.gap_us / 1000u, gs.max_gap_us / 1000u);
                for (unsigned c = 0; c < 9u; ++c) say(" %llu*%lu", kernel.audio().channel_state(c).buffers, static_cast<unsigned long>(kernel.audio().channel_state(c).sample_count));
                say("\n   clock slips %.0f ms, syscall floors %llu\n", g_pace.offset_us / 1000.0, kernel.threads().time_floor_advances());
                unsigned full = 0;
                for (u32 k = 0; k < 255u; ++k) full += rt.memory().load32(0x041FF000u + k * 4u) >> 24 == 0xFFu;
                say("   linear free %lu KB, heap used %lu of %lu KB\n", static_cast<unsigned long>(linearSpaceFree() / 1024u), static_cast<unsigned long>(mallinfo().uordblks / 1024u), static_cast<unsigned long>((fake_heap_end - fake_heap_start) / 1024));
                say("   early submits %llu command, %llu vertex, peak %lu words; splits %llu, draws %llu, raw %llu, joined %llu\n", g.command_flushes, g.arena_flushes, static_cast<unsigned long>(g.cmd_peak_words), g.splits, g.draws, g.raw_draws, g.joined);
                say("   sun %u of 255, blocks %llu; exposure copies %llu, pixel %08lX\n", full, static_cast<unsigned long long>(gpu->gpu_stats().stencil_blocks), static_cast<unsigned long long>(gpu->gpu_stats().sample_copies), static_cast<unsigned long>(rt.memory().load32(0x0417C000u + (50u * 256u + 100u) * 4u)));
            }
            for (; last_unknown < motorstorm::fault::kRecords && motorstorm::fault::records[last_unknown].pc != 0u; ++last_unknown) {
                const auto &r = motorstorm::fault::records[last_unknown];
                say("[FAULT] pc %08lX to %08lX, ra %08lX\n", r.pc, r.address, r.guest_ra);
            }
            drawn = busy, drain_waited = waited, mixed = sounds, gpu_waited = on_gpu, gpu_drew = gpu_busy;
            shown = 0, idle = 0, longest = 0, last_second = now;
        }
        if (dump_every != 0u && vblank >= dump_from && vblank % dump_every == 0u) {
            std::vector<std::uint8_t> rgb;
            if (async->call_idle([&](ge::GeRenderer &) { return gpu->read_top_screen(rgb); })) {
                char name[32];
                std::snprintf(name, sizeof name, "/%06llu.bmp", static_cast<unsigned long long>(vblank));
                write_bmp(frames + name, rgb, 400u, 240u);
            }
        }
        if (!limits.empty() && vblank + dump_every > dump_from) {
            const auto k = (vblank + dump_every - 1u - dump_from) / dump_every;
            hle::g_draw_limit = k < limits.size() ? limits[k] : ~0ul;
        }
        if (draws_at != 0u && vblank == draws_at) kernel.ge().draw_log = std::fopen("sdmc:/arctic-edge/draws.txt", "w");
        if (draws_at != 0u && vblank == draws_at + 2u) {
            async->drain();
            if (auto *f = kernel.ge().draw_log; f != nullptr) kernel.ge().draw_log = nullptr, std::fclose(f);
        }
#ifdef SAMPLE
        g_sampling = vblank > 2350u;
        if (vblank == stop_at) {
            g_sample_end = true;
            if (FILE *f = std::fopen("sdmc:/arctic-edge/samples.bin", "wb")) { std::fwrite(g_samples.data(), 4, g_samples.size(), f); std::fclose(f); }
        }
#endif
        if (stop_at != 0u && vblank >= stop_at) { rt.stop("Reached the last vblank"); throw psprecomp::FrontierHalt{}; }
    };
#ifdef SAMPLE
    g_samples.reserve(400000);
    threadCreate(sampler, nullptr, 4096, 0x20, 0, true);
#endif
    kernel.display().on_flip = kernel.display().on_vblank;
    say("Starting the game\n");
    Watched watched{gpu, async, &rt, &kernel};
    g_watching = true;
    s32 priority = 0x30;
    svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
    const Thread watcher = threadCreate(watch_freeze, &watched, 16u << 10, priority - 1, 0, false); // above the game, which may be spinning
    try { rt.run(entry, ~0ull); }
    catch (const psprecomp::FrontierHalt &) {}
    catch (const std::exception &e) { rt.stop(std::string("Exception: ") + e.what()); }
    g_watching = false;
    if (watcher != nullptr) threadJoin(watcher, U64_MAX), threadFree(watcher);
    aptUnhook(&suspend);
    threadOnException(nullptr, nullptr, nullptr);
    kernel.audio().set_sink(nullptr);
    sound->stop();
    kernel.sas().join();
    async->drain();
    say("[END] %s\n pc %08lX ra %08lX thread %d vblank %llu\n interpreter %llu, faults %lu\n", rt.stop_reason().c_str(),
        static_cast<unsigned long>(rt.cpu().pc), static_cast<unsigned long>(rt.cpu().gpr[31]), kernel.threads().current_thread_id(),
        static_cast<unsigned long long>(kernel.threads().vblank_count()), static_cast<unsigned long long>(interpreter.entries()),
        static_cast<unsigned long>(motorstorm::fault::count));
    motorstorm::install_atrac(rt); // drops the streams, which use the worker
    g_sound_worker.stop();
    kernel_owner.reset(); // the worker, then the renderer, before gfxExit
}
} // namespace

int main() {
    setenv("DRAWVERT", "80011C", 1); // tests: the vertices of these draws go to the draw log
    osSetSpeedupEnable(true);
    gfxInitDefault();
    consoleInit(GFX_BOTTOM, nullptr);
    std::cout.rdbuf(nullptr);
    mkdir(kBase, 0777);
    std::remove("sdmc:/arctic-edge/log-previous.txt"); // starting again must not lose a freeze's log
    std::rename("sdmc:/arctic-edge/log.txt", "sdmc:/arctic-edge/log-previous.txt");
    g_log = std::fopen("sdmc:/arctic-edge/log.txt", "w");
    LightLock_Init(&g_say_lock);
    std::remove("sdmc:/arctic-edge/relaunch.txt"); // of build 2
    if (!enough_memory()) { no_memory(); if (g_log != nullptr) std::fclose(g_log); gfxExit(); return 0; }
    romfsInit();
    say("MotorStorm: Arctic Edge, version " VERSION "\n\n");
    say("Memory %lu MB, type %d (was %lu, %08lX)\n", static_cast<unsigned long>(osGetMemRegionSize(MEMREGION_APPLICATION) >> 20), osGetApplicationMemType(),
        static_cast<unsigned long>(g_memory_before >> 20), static_cast<unsigned long>(g_memory_result));
    try { run_game(); }
    catch (const std::exception &e) { say("[END] Error: %s\n", e.what()); }
    wait_exit();
    if (g_log != nullptr) std::fclose(g_log);
    romfsExit();
    gfxExit();
    return 0;
}
