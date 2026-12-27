// sceAtrac3plus for the game's soundtrack: the encoded data the game streams in
// is copied out of its buffer as it is announced, so the write position it is
// told to use never has to wrap.
#include "motorstorm.hpp"

#include "p3p3ds/atrac3plus.hpp"
#include "p3p3ds/host_worker.hpp"

#include <algorithm>
#include <cstring>
#include <map>
#include <memory>

namespace motorstorm {
p3p3ds::HostWorker *sound_worker;
unsigned long music_blocks, music_starved;
namespace {
using psprecomp::AllegrexContext;
using psprecomp::Runtime;

constexpr std::uint32_t kBadId = 0x80630005u, kBadData = 0x80630006u, kNoData = 0x80630023u, kAllDecoded = 0x80630024u,
                        kTooMuch = 0x80630018u;
constexpr std::uint32_t kFrame = 2048u; // samples per ATRAC3+ frame

std::uint32_t le32(const std::uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | static_cast<std::uint32_t>(p[3]) << 24; }
std::uint32_t le16(const std::uint8_t *p) { return p[0] | p[1] << 8; }

struct Header {
    std::uint32_t size{}, data{}, channels{}, block{}, samples{}, delay{};
    std::int32_t loop_start{}, loop_end{-1};
};

bool parse(const std::vector<std::uint8_t> &b, Header &h) {
    if (b.size() < 12u || std::memcmp(b.data(), "RIFF", 4) != 0 || std::memcmp(b.data() + 8, "WAVE", 4) != 0) return false;
    h.size = le32(&b[4]) + 8u;
    std::uint32_t encoder = 0u, loop_offset = 0u;
    for (std::size_t at = 12u; at + 8u <= b.size();) {
        const auto length = le32(&b[at + 4u]);
        const auto *id = &b[at];
        const auto *p = id + 8;
        if (std::memcmp(id, "data", 4) == 0) { h.data = static_cast<std::uint32_t>(at + 8u); break; }
        if (length > b.size() - at - 8u) return false;
        if (std::memcmp(id, "fmt ", 4) == 0 && length >= 16u) {
            if (le16(p) != 0xFFFEu) return false; // ATRAC3+ only: all this game has
            h.channels = le16(p + 2);
            h.block = le16(p + 12);
        } else if (std::memcmp(id, "fact", 4) == 0 && length >= 4u) {
            h.samples = le32(p);
            if (length >= 8u) encoder = le32(p + 4);
            loop_offset = length >= 12u ? le32(p + 8) : encoder;
        } else if (std::memcmp(id, "smpl", 4) == 0 && length >= 60u && le32(p + 28) != 0u) {
            h.loop_start = static_cast<std::int32_t>(le32(p + 44));
            h.loop_end = static_cast<std::int32_t>(le32(p + 48));
        }
        at += 8u + length + (length & 1u);
    }
    if (h.block == 0u || h.data == 0u || h.data >= h.size || (h.channels != 1u && h.channels != 2u)) return false;
    h.delay = 368u + encoder; // the decoder's own delay comes first
    if (h.loop_end >= 0) { h.loop_start -= static_cast<std::int32_t>(loop_offset); h.loop_end -= static_cast<std::int32_t>(loop_offset); }
    if (h.samples == 0u) h.samples = (h.size - h.data) / h.block * kFrame - h.delay;
    return true;
}

struct Stream {
    Header h;
    std::uint32_t buffer{}, capacity{};
    std::uint32_t next_offset{};             // file offset of the next byte the game has to supply
    std::vector<std::uint8_t> held;          // encoded data not decoded yet
    std::size_t head{};
    std::vector<std::uint8_t> whole;         // a file that fits in the buffer stays complete
    std::unique_ptr<p3p3ds::atrac3plus::Decoder> decoder;
    std::uint32_t next_frame{};              // frame number at `head`
    std::uint32_t position{};                // samples handed to the game
    std::int32_t loops{};
    bool ended{};
    std::int16_t pcm[kFrame * 2u]{};
    std::uint32_t pcm_frame{~0u};
    // The next frame, decoded on the other core while the game goes on.
    std::vector<std::uint8_t> ahead_bytes;
    std::int16_t ahead[kFrame * 2u]{};
    std::uint32_t ahead_frame{~0u};
    std::uint64_t ticket{};

    ~Stream() { join(); }
    void join() {
        if (ticket == 0u) return;
        while (!sound_worker->done(ticket)) sound_worker->retry_pause();
        (void)sound_worker->take_result(ticket);
        ticket = 0u;
    }
    void decode(const std::uint8_t *frame, std::int16_t *to) {
        static thread_local std::int16_t raw[kFrame * 2u];
        if (decoder->decode({frame, h.block}, {raw, kFrame * h.channels}) < 0) std::fill(std::begin(raw), std::end(raw), std::int16_t{0});
        for (std::uint32_t i = 0; i < kFrame; ++i) {
            to[2u * i] = raw[h.channels * i];
            to[2u * i + 1u] = raw[h.channels * i + h.channels - 1u];
        }
    }
    void decode_ahead() {
        if (sound_worker == nullptr || !sound_worker->threaded() || ended || ticket != 0u || ahead_frame != ~0u) return;
        if (pcm_frame == ~0u || next_frame != pcm_frame + 1u) return; // a loop starts again: in order
        const std::uint8_t *frame = nullptr;
        if (!whole.empty()) {
            const auto at = frame_offset(next_frame);
            if (at + h.block > whole.size()) return;
            frame = &whole[at];
        } else {
            if (held_bytes() < h.block) return;
            frame = &held[head];
        }
        ahead_bytes.assign(frame, frame + h.block); // `held` may move
        ahead_frame = next_frame;
        ticket = sound_worker->submit([this]() -> std::int64_t { decode(ahead_bytes.data(), ahead); return 0; });
    }

    [[nodiscard]] std::uint32_t end_sample() const {
        return loops != 0 && h.loop_end >= 0 ? std::min(h.samples, static_cast<std::uint32_t>(h.loop_end) + 1u) : h.samples;
    }
    [[nodiscard]] std::uint32_t frame_offset(std::uint32_t frame) const { return h.data + frame * h.block; }
    // One frame before the loop start is decoded again so its overlap is right.
    [[nodiscard]] std::uint32_t loop_frame() const {
        const auto frame = (h.delay + static_cast<std::uint32_t>(std::max<std::int32_t>(0, h.loop_start))) / kFrame;
        return frame > 0u ? frame - 1u : 0u;
    }
    // End of the data worth streaming: past the loop end nothing is played.
    [[nodiscard]] std::uint32_t stream_end() const {
        return std::min(h.size, frame_offset((h.delay + end_sample() - 1u) / kFrame + 1u));
    }
    [[nodiscard]] std::uint32_t held_bytes() const { return static_cast<std::uint32_t>(held.size() - head); }
    [[nodiscard]] std::uint32_t wanted() const {
        if (!whole.empty()) return 0u;
        const auto room = capacity > held_bytes() ? capacity - held_bytes() : 0u;
        return std::min(room, stream_end() > next_offset ? stream_end() - next_offset : 0u);
    }
    void supplied(const std::uint8_t *bytes, std::uint32_t count) {
        if (head > held.size() / 2u) { held.erase(held.begin(), held.begin() + static_cast<std::ptrdiff_t>(head)); head = 0u; }
        held.insert(held.end(), bytes, bytes + count);
        next_offset += count;
        if (loops != 0 && next_offset >= stream_end()) next_offset = frame_offset(loop_frame());
    }
    bool decode_next() {
        const std::uint8_t *frame = nullptr;
        if (!whole.empty()) {
            const auto at = frame_offset(next_frame);
            if (at + h.block > whole.size()) return false;
            frame = &whole[at];
        } else {
            if (held_bytes() < h.block) return false;
            frame = &held[head];
            head += h.block;
        }
        join();
        if (ahead_frame == next_frame) std::memcpy(pcm, ahead, sizeof pcm);
        else decode(frame, pcm);
        ahead_frame = ~0u;
        pcm_frame = next_frame++;
        return true;
    }
};

std::map<std::uint32_t, std::unique_ptr<Stream>> streams;
std::uint32_t next_id = 0u;

void put(Runtime &rt, std::uint32_t at, std::uint32_t value) {
    if (at != 0u && rt.memory().contains(at, 4u)) rt.memory().store32(at, value);
}
Stream *find(AllegrexContext &c) {
    const auto it = streams.find(c.gpr[4]);
    if (it != streams.end()) return it->second.get();
    c.set_gpr(2, kBadId);
    return nullptr;
}
// What the hardware reports: frames still buffered, or that no more data is needed.
std::uint32_t remaining(const Stream &st) {
    if (!st.whole.empty()) return 0xFFFFFFFFu;
    if (st.loops == 0 && st.next_offset >= st.stream_end()) return 0xFFFFFFFEu;
    return st.held_bytes() / st.h.block;
}
} // namespace

void install_atrac(Runtime &rt) {
    streams.clear();
    const auto reg = [&rt](std::uint32_t nid, Runtime::HleFunction fn) { rt.register_hle("sceAtrac3plus", nid, std::move(fn)); };
    reg(0x7A20E7AFu, [](Runtime &r, AllegrexContext &c) { // sceAtracSetDataAndGetID
        const auto buffer = c.gpr[4], capacity = c.gpr[5];
        if (capacity < 128u || !r.memory().contains(buffer, capacity)) { c.set_gpr(2, kBadData); return; }
        std::vector<std::uint8_t> bytes(capacity);
        r.memory().copy_out(buffer, bytes);
        auto st = std::make_unique<Stream>();
        if (!parse(bytes, st->h)) { log("[ATRAC] unknown data"); c.set_gpr(2, kBadData); return; }
        st->decoder = p3p3ds::atrac3plus::Decoder::create(static_cast<int>(st->h.channels), static_cast<int>(st->h.block));
        if (!st->decoder) { c.set_gpr(2, kBadData); return; }
        st->buffer = buffer;
        st->capacity = capacity;
        if (st->h.size <= capacity) {
            bytes.resize(st->h.size);
            st->whole = std::move(bytes);
        } else {
            st->held.assign(bytes.begin() + st->h.data, bytes.end());
            st->next_offset = capacity;
        }
        std::uint32_t id = 0u;
        while (streams.contains(id)) ++id;
        log("[ATRAC] id " + std::to_string(id) + " size " + std::to_string(st->h.size) + " buffer " + std::to_string(capacity) + " samples " +
            std::to_string(st->h.samples) + " loop " + std::to_string(st->h.loop_start) + ".." + std::to_string(st->h.loop_end));
        streams[id] = std::move(st);
        c.set_gpr(2, id);
    });
    reg(0x868120B5u, [](Runtime &, AllegrexContext &c) { // sceAtracSetLoopNum
        if (auto *st = find(c)) { st->loops = static_cast<std::int32_t>(c.gpr[5]); c.set_gpr(2, 0u); }
    });
    reg(0x5D268707u, [](Runtime &r, AllegrexContext &c) { // sceAtracGetStreamDataInfo
        auto *st = find(c);
        if (st == nullptr) return;
        const auto wanted = st->wanted();
        put(r, c.gpr[5], st->buffer);
        put(r, c.gpr[6], wanted);
        put(r, c.gpr[7], wanted != 0u ? st->next_offset : 0u);
        c.set_gpr(2, 0u);
    });
    reg(0x7DB31251u, [](Runtime &r, AllegrexContext &c) { // sceAtracAddStreamData
        auto *st = find(c);
        if (st == nullptr) return;
        const auto count = c.gpr[5];
        if (count > st->wanted()) { c.set_gpr(2, kTooMuch); return; }
        std::vector<std::uint8_t> bytes(count);
        r.memory().copy_out(st->buffer, bytes);
        st->supplied(bytes.data(), count);
        c.set_gpr(2, 0u);
    });
    reg(0x6A8C3CD5u, [](Runtime &r, AllegrexContext &c) { // sceAtracDecodeData(id, out, samples*, end*, remain*)
        auto *st = find(c);
        if (st == nullptr) return;
        const auto out = c.gpr[5], count_ptr = c.gpr[6], end_ptr = c.gpr[7], remain_ptr = c.gpr[8];
        put(r, count_ptr, 0u);
        if (st->ended) { put(r, end_ptr, 1u); c.set_gpr(2, kAllDecoded); return; }
        const auto frame = (st->h.delay + st->position) / kFrame, skip = (st->h.delay + st->position) % kFrame;
        while (st->pcm_frame != frame) {
            if (!st->decode_next()) { put(r, end_ptr, 0u); put(r, remain_ptr, 0u); ++music_starved; c.set_gpr(2, kNoData); return; }
        }
        const auto count = std::min(kFrame - skip, st->end_sample() - st->position);
        if (r.memory().contains(out, count * 4u))
            r.memory().copy_in(out, {reinterpret_cast<const std::uint8_t *>(st->pcm + 2u * skip), count * 4u});
        st->position += count;
        if (st->position >= st->end_sample()) {
            if (st->loops == 0) st->ended = true;
            else {
                if (st->loops > 0) --st->loops;
                st->position = static_cast<std::uint32_t>(std::max<std::int32_t>(0, st->h.loop_start));
                st->next_frame = st->loop_frame();
                st->pcm_frame = ~0u;
            }
        }
        ++music_blocks;
        put(r, count_ptr, count);
        put(r, end_ptr, st->ended ? 1u : 0u);
        put(r, remain_ptr, remaining(*st));
        // Only when this frame is used up to its end is the next one certain to follow.
        if (st->position != 0u && (st->h.delay + st->position) / kFrame == st->next_frame) st->decode_ahead();
        c.set_gpr(2, 0u);
    });
    reg(0xE88F759Bu, [](Runtime &r, AllegrexContext &c) { // sceAtracGetRemainFrame
        if (auto *st = find(c)) { put(r, c.gpr[5], remaining(*st)); c.set_gpr(2, 0u); }
    });
    reg(0x61EB33F5u, [](Runtime &, AllegrexContext &c) { // sceAtracReleaseAtracID
        c.set_gpr(2, streams.erase(c.gpr[4]) != 0u ? 0u : kBadId);
    });
}

} // namespace motorstorm
