// MotorStorm: Arctic Edge (UCUS-98743): what this game needs on top of the
// P3P3DS kernel. Behaviour follows PSPRecomp-MSAE's host (MIT) where noted.
#pragma once
#include "p3p3ds/host_worker.hpp"
#include "p3p3ds/kernel_state.hpp"
#include "psprecomp/runtime.hpp"

#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

namespace motorstorm {

inline constexpr std::uint32_t kBase = 0x08804000u;
inline constexpr std::uint32_t kScene = 0x08A76FDCu;       // current scene
inline constexpr std::uint32_t kSceneObject = 0x08A9E48Cu;
inline constexpr std::uint32_t kBootScene = 0x08A75F90u;

inline constexpr std::uint32_t kMoviePlaying = 0x08AB58E4u, kMovieLoading = 0x08AB58E6u; // bytes
inline constexpr std::uint32_t kMovieSound = 0x08AB58DCu; // its sound stream, -1 for none

using Imports = std::vector<std::tuple<std::string, std::uint32_t, std::uint32_t>>; // library, nid, stub

// Registers every import: first an error for all of them, then the shared
// kernel, then this game's own calls.
void install(psprecomp::Runtime &rt, p3p3ds::KernelState &kernel, const Imports &imports);

// Call once per vblank, before the game runs on.
void on_vblank(psprecomp::Runtime &rt);

// Buttons to add to the player's while skip_intro runs.
std::uint32_t boot_buttons(psprecomp::Runtime &rt, std::uint64_t vblank);

// Set by a host that wants to go straight past the boot logos.
extern bool skip_intro;
// Called for the first use of a call that has no implementation.
extern void (*log)(const std::string &line);

extern p3p3ds::HostWorker *sound_worker; // null: sound is made in place
extern unsigned long music_blocks, music_starved; // decoded, and asked for without data
void install_atrac(psprecomp::Runtime &rt);

} // namespace motorstorm
