// Pure unified pad ownership, ShiftContext dispatch, parked-handbrake predicate,
// and trigger creep/limiter/burnout routing shared by EnginePad, GameInput, and SDL3.
#pragma once

#include <atomic>
#include <cstdint>

#include "core/shared_state.hpp"
#include "core/shift_input.hpp"

namespace mt {

enum class PadClaimStatus : std::uint8_t {
    Rejected = 0,
    Kept = 1,
    Switched = 2,
};

// Lock-free single-owner controller claim tracker with quiet-timeout handoff.
class PadOwnerTracker {
public:
    static constexpr std::uint64_t kDefaultQuietMs = 1000;

    void reset() noexcept;
    [[nodiscard]] PadClaimStatus claim(std::uintptr_t id, std::uint64_t now_ms, bool active,
                                       std::uint64_t quiet_ms = kDefaultQuietMs) noexcept;

private:
    std::atomic<std::uintptr_t> owner_{0};
    std::atomic<std::uint64_t> seen_ms_{0};
    std::atomic<std::uint64_t> active_seen_ms_{0};
};

struct PadShiftDispatch {
    ShiftContext ctx{};
    bool in_plane = false;
};

[[nodiscard]] PadShiftDispatch build_pad_shift_dispatch(const SharedState& s, std::uint64_t now_ms) noexcept;

void apply_pad_shift_output(SharedState& s, const ShiftOutput& o, bool in_plane, bool pad_shifts, std::uint32_t raw,
                            std::uint32_t hands_off_mask, std::uint64_t now_ms, bool allow_gauge_cycle) noexcept;

[[nodiscard]] bool should_hold_parked_handbrake(const SharedState& s, std::uint64_t now_ms,
                                                bool hands_off_held) noexcept;

struct PadTriggerResult {
    bool remapped = false;
    bool kb_yield = false;
    std::int16_t lt = 0;
    std::int16_t rt = 0;
};

[[nodiscard]] PadTriggerResult route_pad_triggers(const SharedState& s, std::uint64_t now_ms, std::int16_t raw_lt,
                                                  std::int16_t raw_rt) noexcept;

[[nodiscard]] float apply_plane_throttle_floor(const SharedState& s, std::uint64_t now_ms, float current_rt) noexcept;

}  // namespace mt
