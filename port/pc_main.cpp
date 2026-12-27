#include <semaphore>
#include <thread>
// PC runner for the port: the 3DS runtime and this game's code with the
// software renderer, a virtual clock and scripted buttons. For finding
// problems quickly; every run of the same script is identical.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
#include <atomic>
#include "motorstorm.hpp"
#include "steps.hpp"
namespace p3p3ds::hle { extern std::atomic<unsigned long> g_draw_limit; }
#include "p3p3ds/interpreter.hpp"
#include "p3p3ds/vfs.hpp"
#include "p3p3ds/ge/async_renderer.hpp"
#include "psprecomp/common.hpp"
#include "psprecomp/elf32.hpp"
#include "frame_dump.hpp"
#include "pcm_mixer.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <thread>
#include <atomic>
#include <map>

#ifdef ARCTIC_PROFILE // see genprof.py: blocks that ran, and accesses to RAM (1) or elsewhere (2)
unsigned char g_prof[0x180000], g_site[200000];
void save_profile(const std::string &path) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char *>(g_prof), sizeof g_prof);
    out.write(reinterpret_cast<const char *>(g_site), sizeof g_site);
}
#endif

// Watchpoint on a guest word (WATCH=<hex address>:<vblank>): who writes it.
#ifdef _WIN32
psprecomp::Runtime *watched_runtime = nullptr;
std::uint32_t watched_address = 0u;
LONG CALLBACK on_watch(EXCEPTION_POINTERS *info) {
    if (info->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP || (info->ContextRecord->Dr6 & 1u) == 0u) return EXCEPTION_CONTINUE_SEARCH;
    info->ContextRecord->Dr6 = 0u;
    static int seen = 0;
    if (seen++ < 24) {
        const auto &cpu = watched_runtime->cpu();
        std::printf("[WATCH] %08X = %08X, pc %08X ra %08X stack", static_cast<unsigned>(watched_address),
                    static_cast<unsigned>(watched_runtime->memory().load32(watched_address)), static_cast<unsigned>(cpu.pc), static_cast<unsigned>(cpu.gpr[31]));
        for (std::uint32_t at = cpu.gpr[29]; at < cpu.gpr[29] + 0x300u && at < 0x09FF0000u; at += 4u)
            if (const auto w = watched_runtime->memory().load32(at); w >= 0x08804000u && w < 0x08A5B000u && (w & 3u) == 0u) std::printf(" %08X", static_cast<unsigned>(w));
        std::printf("\n");
    }
    return EXCEPTION_CONTINUE_EXECUTION;
}
void set_watch(psprecomp::Runtime &rt, std::uint32_t address) {
    watched_runtime = &rt;
    watched_address = address;
    AddVectoredExceptionHandler(1, on_watch);
    const auto host = reinterpret_cast<DWORD64>(rt.memory().raw_pointer(address, 4u));
    HANDLE self{};
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &self, 0, FALSE, DUPLICATE_SAME_ACCESS);
    std::thread([self, host] { // a thread cannot set its own debug registers
        SuspendThread(self);
        CONTEXT c{};
        c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
        GetThreadContext(self, &c);
        c.Dr0 = host;
        c.Dr7 = 1u | (1u << 16) | (3u << 18); // write, four bytes
        SetThreadContext(self, &c);
        ResumeThread(self);
    }).join();
}
#endif

int main(int argc, char **argv) {
    SetUnhandledExceptionFilter([](EXCEPTION_POINTERS *e) -> LONG { // where, for the /MAP file
        std::fprintf(stderr, "CRASH %08lX at +%llX, address %llX\n", e->ExceptionRecord->ExceptionCode, static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(e->ExceptionRecord->ExceptionAddress) - reinterpret_cast<std::uintptr_t>(GetModuleHandleA(nullptr))), static_cast<unsigned long long>(e->ExceptionRecord->ExceptionInformation[1]));
        void *frames[24];
        const auto n = RtlCaptureStackBackTrace(0, 24, frames, nullptr);
        for (unsigned i = 0; i < n; ++i) std::fprintf(stderr, "FRAME +%llX\n", static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(frames[i]) - reinterpret_cast<std::uintptr_t>(GetModuleHandleA(nullptr))));
        return EXCEPTION_EXECUTE_HANDLER;
    });
    std::string elf_path, iso, input, frames, wav, ms0 = "out/ms0", ram_out;
    std::uint64_t every = 30, stop = 600, from = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const auto v = [&] { return std::string(i + 1 < argc ? argv[++i] : ""); };
        if (a == "--elf") elf_path = v();
        else if (a == "--iso") iso = v();
        else if (a == "--input") input = v();
        else if (a == "--frames") frames = v();
        else if (a == "--every") every = std::stoull(v());
        else if (a == "--from") from = std::stoull(v());
        else if (a == "--stop") stop = std::stoull(v());
        else if (a == "--wav") wav = v();
        else if (a == "--ms0") ms0 = v();
        else if (a == "--skip-intro") motorstorm::skip_intro = true;
        else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
    }
    try {
        const auto elf = psprecomp::Elf32Image::from_file(elf_path);
        static psprecomp::Runtime rt;
        const auto entry = elf.runtime_entry(motorstorm::kBase);
        (void)elf.load_and_relocate(rt.memory(), motorstorm::kBase);
        const auto module = elf.find_module_info(rt.memory(), motorstorm::kBase);
        if (!module) throw std::runtime_error("no module info");
        static p3p3ds::KernelState kernel;
        // argc/argv as the PSP starts a disc game: the path at the top of the stack.
        const std::string arg = "disc0:/PSP_GAME/SYSDIR/EBOOT.BIN";
        const std::uint32_t arg_at = 0x09FFFC00u, sp = 0x09FFFB00u;
        for (std::uint32_t i = 0; i <= arg.size(); ++i) rt.memory().store8(arg_at + i, i < arg.size() ? static_cast<std::uint8_t>(arg[i]) : 0u);
        psprecomp::register_generated_functions(rt);
        kernel.umd().set_medium_present(true);
        kernel.io().mount("disc0:", std::make_shared<p3p3ds::vfs::IsoFileSystem>(iso));
        kernel.io().set_fast_io(true);
        std::filesystem::create_directories(ms0);
        kernel.io().mount("ms0:", std::make_shared<p3p3ds::vfs::HostFileSystem>(ms0), true);
        kernel.savedata().root = std::filesystem::path(ms0) / "PSP" / "SAVEDATA";
        kernel.savedata().auto_choice = [](const p3p3ds::hle::SavedataDialog &d) {
            std::printf("[SAVE] list dialog kind %d, %zu slots\n", static_cast<int>(d.kind), d.slots.size());
            return 0;
        };
        kernel.threads().init_root_thread("root", entry, sp, module->gp);
        rt.cpu().gpr[28] = module->gp;
        rt.cpu().gpr[29] = sp;
        rt.cpu().gpr[26] = 0x09FFFF00u;
        rt.cpu().gpr[4] = static_cast<std::uint32_t>(arg.size() + 1u);
        rt.cpu().gpr[5] = arg_at;
        rt.cpu().gpr[31] = p3p3ds::hle::ThreadManager::kThreadReturnSentinel;
        motorstorm::Imports imports;
        std::set<std::uint32_t> stubs;
        for (const auto &import : elf.scan_imports(rt.memory(), *module)) {
            stubs.insert(import.stub_address);
            imports.emplace_back(import.library, import.nid, import.stub_address);
        }
        kernel.modules().set_host_imports(imports);
        kernel.threads().set_import_stubs(std::move(stubs));
        motorstorm::install(rt, kernel, imports);
        if (std::getenv("SOUNDWORKER")) { // as on the console: sound made ahead on another thread
            static std::thread thread;
            static std::counting_semaphore<1000000> wake{0};
            static p3p3ds::HostWorker worker;
            p3p3ds::HostWorkerHooks hooks;
            hooks.start = [](void (*f)(void *), void *arg) { thread = std::thread(f, arg); return true; };
            hooks.join = [] { thread.join(); };
            hooks.signal = [] { wake.release(); };
            hooks.idle_wait = [] { wake.acquire(); };
            hooks.retry_wait = [] { std::this_thread::yield(); };
            worker.start(std::move(hooks));
            kernel.sas().worker = motorstorm::sound_worker = &worker;
        }
        if (const char *path = std::getenv("DUMP")) { // relocated image, for reading the game's code
            std::vector<std::uint8_t> image(0x300000u);
            rt.memory().copy_out(0x08800000u, image);
            std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char *>(image.data()), static_cast<std::streamsize>(image.size()));
        }
        static p3p3ds::Interpreter interpreter;
        p3p3ds::install_interpreter_fallback(&interpreter);
        {
            std::ifstream in(input);
            const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            if (input.ends_with(".txt")) kernel.input().source = std::make_shared<p3p3ds::input::InputScript>(p3p3ds::input::InputScript::parse(text));
            else kernel.input().source = std::make_shared<motorstorm::Steps>(rt, text);
        }
        p3p3ds::PcmMixer mixer(wav);
        kernel.audio().set_sink([&mixer](unsigned, std::uint64_t start, const std::vector<std::int16_t> &pcm) { mixer.add(start, pcm); });
        kernel.ge().skip_rasterization = from > 0;
        const bool sparse = std::getenv("SPARSE") != nullptr; // draw only shortly before each picture
        if (!frames.empty()) std::filesystem::create_directories(frames);
        std::uint32_t scene = 0u;
        const auto started = std::chrono::steady_clock::now();
        kernel.display().on_vblank = [&](const p3p3ds::hle::DisplayFramebufInfo &fb) {
            const auto vblank = kernel.threads().vblank_count();
#ifdef _WIN32
            if (const char *at = std::getenv("WATCH")) {
                char *end = nullptr;
                const auto address = static_cast<std::uint32_t>(std::strtoul(at, &end, 16));
                if (vblank == std::strtoull(end + 1, nullptr, 10)) set_watch(rt, address);
            }
#endif
            if (const char *at = std::getenv("RAMDUMP")) { // RAMDUMP=<vblank>,<vblank>,... : guest RAM to ram-<vblank>.bin in the ms0 folder
                static std::uint64_t last = ~0ull;
                if (vblank != last && ("," + std::string(at) + ",").find("," + std::to_string(vblank) + ",") != std::string::npos) {
                    std::vector<std::uint8_t> ram(0x2000000u);
                    rt.memory().copy_out(0x08000000u, ram);
                    std::ofstream(ms0 + "/ram-" + std::to_string(vblank) + ".bin", std::ios::binary).write(reinterpret_cast<const char *>(ram.data()), static_cast<std::streamsize>(ram.size()));
                }
                last = vblank;
            }
            if (std::getenv("SUN") && vblank % 60u == 0u) {
                unsigned full = 0;
                for (std::uint32_t k = 0; k < 255u; ++k) full += rt.memory().load32(0x041FF000u + k * 4u) >> 24 == 0xFFu;
                std::printf("[SUN] %llu %u of 255, first %08X\n", static_cast<unsigned long long>(vblank), full, static_cast<unsigned>(rt.memory().load32(0x041FF000u)));
            }
            if (const char *list = std::getenv("LIMITS"); list != nullptr && vblank + every > from) { // see g_draw_limit: one number per picture
                std::istringstream in(list);
                unsigned long n = ~0ul;
                for (auto k = (vblank + every - 1u - from) / every + 1u; k != 0u; --k) if (!(in >> n)) n = ~0ul;
                p3p3ds::hle::g_draw_limit = n;
            }
            if (const char *at = std::getenv("DRAWLOG")) { // one frame's draws to stderr
                const auto first = std::strtoull(at, nullptr, 10);
                if (vblank == first) kernel.ge().draw_log = stderr;
                if (vblank == first + (std::getenv("DRAWLOGN") ? std::strtoull(std::getenv("DRAWLOGN"), nullptr, 10) : 2u)) kernel.ge().draw_log = nullptr;
            }
            if (vblank >= from) kernel.ge().skip_rasterization = sparse && every - vblank % every > 60u; // long enough for the exposure to settle
            if (const auto now = rt.memory().load32(motorstorm::kScene); now != scene) {
                scene = now;
                std::printf("[SCENE] vblank %llu: %08X\n", static_cast<unsigned long long>(vblank), static_cast<unsigned>(now));
            }
            if (!frames.empty() && vblank >= from && vblank % every == 0) {
                char name[40];
                std::snprintf(name, sizeof name, "/%06llu.bmp", static_cast<unsigned long long>(vblank));
                p3p3ds::write_bmp(frames + name, p3p3ds::framebuffer_rgb(rt.memory(), fb.topaddr, static_cast<std::uint32_t>(fb.bufferwidth), static_cast<std::uint32_t>(fb.pixelformat)));
            }
            std::fflush(stdout);
            if (vblank >= stop) { rt.stop("Reached the last vblank"); throw psprecomp::FrontierHalt{}; }
        };
        // A game thread that never lets the clock reach the next vblank is stuck:
        // list what it called in the meantime.
        std::atomic<std::uint64_t> beat{0};
        const auto on_vblank = kernel.display().on_vblank;
        kernel.display().on_vblank = [&, on_vblank](const p3p3ds::hle::DisplayFramebufInfo &fb) { ++beat; motorstorm::on_vblank(rt); on_vblank(fb); };
        std::thread([&] {
            for (std::uint64_t last = ~0ull;;) {
                if (beat == last) {
                    std::printf("[STUCK] vblank %llu, last import at %08X, ra %08X, thread %d\n", static_cast<unsigned long long>(kernel.threads().vblank_count()),
                                static_cast<unsigned>(rt.cpu().pc), static_cast<unsigned>(rt.cpu().gpr[31]), kernel.threads().current_thread_id());
                    std::map<std::string, int> seen;
                    for (int i = 0; i < 2000; ++i) {
                        char at[48];
                        const auto pc = rt.cpu().pc, ra = rt.cpu().gpr[31];
                        std::snprintf(at, sizeof at, "pc %08X ra %08X", static_cast<unsigned>(pc), static_cast<unsigned>(ra));
                        std::string key = at;
                        for (const auto &[library, nid, stub] : imports) if (stub == pc) key += " " + library + " " + psprecomp::hex32(nid);
                        ++seen[key];
                        std::this_thread::sleep_for(std::chrono::microseconds(300));
                    }
                    for (const auto &[key, n] : seen) if (n > 10) std::printf("  %5d %s\n", n, key.c_str());
                    for (const auto *t = kernel.threads().get_thread(2); t != nullptr; t = nullptr) { // main thread: likely callers
                        const auto sp = t->status == p3p3ds::hle::InternalThreadState::Running ? rt.cpu().gpr[29] : t->context.gpr[29];
                        std::printf("  stack %08X:", static_cast<unsigned>(sp));
                        for (std::uint32_t at = sp; at < sp + 0x400u && at < 0x09FF0000u; at += 4u)
                            if (const auto w = rt.memory().load32(at); w >= 0x08804000u && w < 0x08A5B000u && (w & 3u) == 0u) std::printf(" %08X", static_cast<unsigned>(w));
                        std::printf("\n");
                    }
                    std::fflush(stdout);
                    if (beat == last) std::_Exit(3); // otherwise it was only slow
                }
                last = beat;
                std::this_thread::sleep_for(std::chrono::seconds(30));
            }
        }).detach();
        try { rt.run(entry, ~std::uint64_t{0}); }
        catch (const psprecomp::FrontierHalt &) {}
        catch (const std::exception &e) { rt.stop(std::string("Exception: ") + e.what()); }
        mixer.finish();
        const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
#ifdef ARCTIC_PROFILE
        if (const char *path = std::getenv("PROFILE")) save_profile(path);
#endif
        std::printf("[END] %s\n  pc %08X ra %08X thread %d vblank %llu, %.1f s\n", rt.stop_reason().c_str(), static_cast<unsigned>(rt.cpu().pc),
                    static_cast<unsigned>(rt.cpu().gpr[31]), kernel.threads().current_thread_id(),
                    static_cast<unsigned long long>(kernel.threads().vblank_count()), wall);
        std::printf("  interpreter: %llu entries, %llu places, %llu instructions\n", static_cast<unsigned long long>(interpreter.entries()),
                    static_cast<unsigned long long>(interpreter.entry_pcs().size()), static_cast<unsigned long long>(interpreter.executed()));
        std::printf("  sound: %llu buffers, %llu samples not silent, peak %d\n", static_cast<unsigned long long>(mixer.buffers()),
                    static_cast<unsigned long long>(mixer.nonzero_frames()), static_cast<int>(mixer.peak()));
        std::fflush(stdout);
        std::_Exit(0);
    } catch (const std::exception &e) {
        std::fprintf(stderr, "Fatal: %s\n", e.what());
        return 1;
    }
}
