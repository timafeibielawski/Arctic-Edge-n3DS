// Drives the player's car in tests: follows the line the other cars have just
// driven, and puts the car back on the track when it does not get on.
#pragma once
#include "p3p3ds/input.hpp"
#include "psprecomp/runtime.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <vector>

namespace motorstorm {

// Positions as x, y (up), z, w. The table holds one entry per car; the player's is among them.
constexpr std::uint32_t kCarPositions = 0x08AAADE0u, kCars = 10u, kPlayerPosition = 0x08AAA3B0u;

class Autopilot {
public:
    // Time attack has no other cars: a line saved from a race on the same track (LINE_OUT) can be given (LINE_IN).
    Autopilot() {
        const char *path = std::getenv("LINE_IN");
        std::FILE *f = path != nullptr ? std::fopen(path, "r") : nullptr;
        if (f == nullptr) return;
        Point p{};
        for (int jump = 0; std::fscanf(f, "%f %f %f %d", &p.x, &p.y, &p.z, &jump) == 4;) p.jump = jump != 0, lines_[0].push_back(p);
        std::fclose(f);
        given_ = true;
    }
    void save_line() const {
        const char *path = std::getenv("LINE_OUT");
        std::FILE *f = path != nullptr ? std::fopen(path, "w") : nullptr;
        if (f == nullptr) return;
        const std::vector<Point> *best = &lines_[0];
        for (const auto &line : lines_) if (line.size() > best->size()) best = &line;
        for (const auto &p : *best) std::fprintf(f, "%f %f %f %d\n", static_cast<double>(p.x), static_cast<double>(p.y), static_cast<double>(p.z), p.jump ? 1 : 0);
        std::fclose(f);
    }
    p3p3ds::input::PadState drive(psprecomp::Runtime &rt, std::uint64_t vblank) {
        namespace b = p3p3ds::input::button;
        const Point me = at(rt, kPlayerPosition);
        std::uint32_t mine = 0;
        for (std::uint32_t i = 1; i < kCars; ++i) if (distance(at(rt, kCarPositions + i * 16u), me) < distance(at(rt, kCarPositions + mine * 16u), me)) mine = i;
        for (std::uint32_t i = 0; i < kCars; ++i) {
            const Point p = at(rt, kCarPositions + i * 16u);
            auto &line = lines_[i];
            if (given_ || i == mine || (p.x == 0.0f && p.z == 0.0f)) continue;
            if (line.empty() || distance(line.back(), p) > 3.0f) {
                line.push_back({p.x, p.y, p.z, !line.empty() && distance(line.back(), p) > 40.0f}); // put back on the track: a new piece
            }
        }
        p3p3ds::input::PadState pad{};
        pad.buttons = b::RTrigger;
        const float moved = distance(me, last_);
        if (moved > 0.02f && moved < 5.0f) { // the direction of travel, smoothed
            dir_x_ = dir_x_ * 0.8f + (me.x - last_.x) / moved * 0.2f;
            dir_z_ = dir_z_ * 0.8f + (me.z - last_.z) / moved * 0.2f;
            way += moved;
            speed_ = speed_ * 0.9f + moved * 0.1f;
        }
        last_ = me;
        if (distance(me, stuck_at_) > 25.0f) stuck_at_ = me, stuck_since_ = vblank;
        if (vblank - stuck_since_ > 150u) { // stands still: "reset to track"
            pad.buttons = (vblank / 8u) % 2u ? static_cast<std::uint32_t>(b::Select) : 0u;
            if (vblank - stuck_since_ > 210u) stuck_since_ = vblank, ++resets;
            return pad;
        }
        // The point some way ahead on the nearest line that leads the way the car goes.
        const Point *target = nullptr;
        const float reach = 10.0f + std::min(speed_, 2.0f) * 16.0f;
        float best = 60.0f;
        for (const auto &line : lines_) {
            for (std::size_t k = 0; k + 1u < line.size(); ++k) {
                const float d = distance(line[k], me);
                if (d >= best) continue;
                std::size_t ahead = k;
                float way = 0.0f;
                while (ahead + 1u < line.size() && !line[ahead + 1u].jump && way < reach) way += distance(line[ahead], line[ahead + 1u]), ++ahead;
                if (way < 8.0f) continue;
                best = d, target = &line[ahead];
            }
        }
        if (target == nullptr) return pad;
        const float tx = target->x - me.x, tz = target->z - me.z;
        const float side = dir_x_ * tz - dir_z_ * tx, front = dir_x_ * tx + dir_z_ * tz; // side > 0: to the left
        const float angle = std::atan2(side, front);
        pad.analog_x = static_cast<std::uint8_t>(std::clamp(128.0f - angle * 170.0f, 0.0f, 255.0f));
        if (std::getenv("PILOT") && ++calls_ % 4u == 0u) std::printf("[PILOT] %llu me %.1f %.1f dir %.2f %.2f moved %.3f target %.1f %.1f best %.1f angle %.2f stick %d\n", static_cast<unsigned long long>(vblank), me.x, me.z, dir_x_, dir_z_, moved, target->x, target->z, best, angle, pad.analog_x);
        if (std::fabs(angle) > 0.9f) pad.buttons = (vblank / 4u) % 2u ? static_cast<std::uint32_t>(b::RTrigger) : 0u;
        return pad;
    }
    unsigned resets{};
    float way{};

private:
    struct Point { float x, y, z; bool jump; };
    static Point at(psprecomp::Runtime &rt, std::uint32_t address) {
        const auto f = [&](std::uint32_t k) { return std::bit_cast<float>(rt.memory().load32(address + k)); };
        return {f(0), f(4), f(8), false};
    }
    static float distance(const Point &a, const Point &b) {
        const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
        return std::sqrt(x * x + y * y + z * z);
    }
    std::array<std::vector<Point>, kCars> lines_;
    Point last_{}, stuck_at_{};
    float dir_x_{}, dir_z_{}, speed_{};
    std::uint64_t stuck_since_{};
    unsigned calls_{};
    bool given_{};
};

} // namespace motorstorm
