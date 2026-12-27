// Scripted input for tests, on the PC and on the 3DS.
#pragma once
#include "autopilot.hpp"
#include "motorstorm.hpp"
#include "p3p3ds/input.hpp"

#include <cstdio>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace motorstorm {

// Steps that follow the game rather than the clock, one per line:
//   press <buttons> [vblanks held]   wait <vblanks>   hold <buttons>
//   until <vblank>  stick <x> <y>   scene <hex> [longest wait]   repeat <n> ... end
//   drive <vblanks>: the autopilot races until the race is over, or that long
class Steps final : public p3p3ds::input::InputSource {
public:
    Steps(psprecomp::Runtime &rt, const std::string &text) : rt_(rt) {
        std::istringstream in(text);
        std::vector<std::pair<std::size_t, int>> loops;
        for (std::string line; std::getline(in, line);) {
            if (const auto hash = line.find('#'); hash != std::string::npos) line.resize(hash);
            std::istringstream words(line);
            std::vector<std::string> w;
            for (std::string one; words >> one;) w.push_back(one);
            if (w.empty()) continue;
            if (w[0] == "repeat") { loops.emplace_back(steps_.size(), std::stoi(w[1])); continue; }
            if (w[0] == "end") {
                const auto [first, n] = loops.back();
                loops.pop_back();
                const std::vector<std::vector<std::string>> body(steps_.begin() + static_cast<std::ptrdiff_t>(first), steps_.end());
                for (int i = 1; i < n; ++i) steps_.insert(steps_.end(), body.begin(), body.end());
                continue;
            }
            steps_.push_back(w);
        }
    }
    p3p3ds::input::PadState sample(std::uint64_t now) override {
        if (drive_until_ != 0u) {
            const auto scene = rt_.memory().load32(motorstorm::kScene);
            if (now < drive_until_ && scene == kSceneRacing) {
                const auto pad = pilot_.drive(rt_, now);
                if (now >= told_ + 600u) say_drive(now, "on"), told_ = now;
                return pad;
            }
            pilot_.save_line();
            say_drive(now, now < drive_until_ ? "over" : "stopped");
            drive_until_ = 0u;
        }
        while (now >= until_) {
            if (release_) { state_.buttons = held_; release_ = false; until_ = now + 12u; continue; }
            if (waiting_ != 0u) {
                if (rt_.memory().load32(motorstorm::kScene) != waiting_ && now < limit_) break;
                if (now >= limit_) std::printf("[STEP] vblank %llu: scene %08X did not come\n", static_cast<unsigned long long>(now), static_cast<unsigned>(waiting_));
                waiting_ = 0u;
            }
            if (at_ == steps_.size()) break;
            const auto &w = steps_[at_++];
            if (w[0] == "press") {
                state_.buttons = held_ | p3p3ds::input::buttons_from_text(w[1]).value();
                until_ = now + (w.size() > 2 ? std::stoull(w[2]) : 8u);
                release_ = true;
            } else if (w[0] == "wait") until_ = now + std::stoull(w[1]);
            else if (w[0] == "hold") state_.buttons = held_ = p3p3ds::input::buttons_from_text(w[1]).value();
            else if (w[0] == "stick") { state_.analog_x = static_cast<std::uint8_t>(std::stoi(w[1])); state_.analog_y = static_cast<std::uint8_t>(std::stoi(w[2])); }
            else if (w[0] == "until") until_ = std::stoull(w[1]);
            else if (w[0] == "scene") { waiting_ = static_cast<std::uint32_t>(std::stoul(w[1], nullptr, 16)); limit_ = now + (w.size() > 2 ? std::stoull(w[2]) : 3000u); }
            else if (w[0] == "drive") { drive_until_ = now + std::stoull(w[1]); return state_; }
            else throw std::runtime_error("unknown step " + w[0]);
        }
        auto out = state_;
        out.buttons |= motorstorm::boot_buttons(rt_, now);
        return out;
    }
private:
    static constexpr std::uint32_t kSceneRacing = 0x08A76064u;
    void say_drive(std::uint64_t now, const char *how) const {
        std::printf("[DRIVE] vblank %llu: race %s, %.0f m driven, put back on the track %u times\n", static_cast<unsigned long long>(now), how, static_cast<double>(pilot_.way), pilot_.resets);
    }
    Autopilot pilot_;
    std::uint64_t drive_until_{}, told_{};
    psprecomp::Runtime &rt_;
    std::vector<std::vector<std::string>> steps_;
    p3p3ds::input::PadState state_;
    std::size_t at_{};
    std::uint32_t held_{}, waiting_{};
    std::uint64_t until_{}, limit_{};
    bool release_{};
};

} // namespace motorstorm
