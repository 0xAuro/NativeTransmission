// Pure real-world vehicle powerband & gearing tune math (ported from DriveLab, MIT License).
// Zero Win32 / VISE dependencies; deterministic and unit-tested.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "core/vehicle_tunes_data.hpp"

namespace mt {

inline constexpr std::size_t kMaxTuneGears = 10;

// Looks up a calibrated real-world tune by 32-bit JOAAT vehicle model hash.
// Returns nullptr if the model has no tune entry.
const tunes_data::TuneEntry* find_vehicle_tune(std::uint32_t model_joaat) noexcept;

// Computes tuned gear ratios into `out[0..count-1]` from stock ratios:
// - Negative (reverse) ratios stay stock.
// - Forward ratios scale by 1 / (gear_scale * gear_div), and when the tune carries
//   real-world forward gear ratios, resamples their log-space step shape while
//   preserving the game's first-to-top gear spread.
std::size_t compute_tuned_ratios(const float* stock, std::size_t count, const tunes_data::TuneEntry& spec,
                                 float* out) noexcept;

// Evaluates the speed-dependent torque multiplier from the tune's piecewise-linear curve
// (or default v^2 launch->full ramp if no curve points exist), clamping reverse gear
// push so reverse never pulls harder than stock 1st gear.
float eval_tune_torque_mult(const tunes_data::TuneEntry& spec, float mph, const float* stock_ratios, std::size_t count,
                            bool in_gear_zero) noexcept;

// Validates stock ratio array & engine definition torque before recording a baseline.
bool tune_baseline_valid(const float* ratios, std::size_t count, float torque) noexcept;

struct VehicleTuneBaseline {
    std::uint32_t joaat = 0;
    std::uint32_t count = 0;
    std::array<float, kMaxTuneGears> stock_ratios{};
    float stock_tq = 0.0f;
    bool tuned_this_session = false;
};

// Fixed-capacity, allocation-free per-session baseline cache & stock-restore tracker.
class VehicleTuneCache {
public:
    static constexpr std::size_t kCapacity = 64;
    static constexpr std::size_t kRestoredCap = 32;

    const VehicleTuneBaseline* find(std::uint32_t joaat, std::uint32_t count = 0u) const noexcept;
    const VehicleTuneBaseline* record_or_get(std::uint32_t joaat, const float* ratios, std::size_t count,
                                             float torque) noexcept;
    void mark_tuned(std::uint32_t joaat, std::uint32_t count = 0u) noexcept;
    bool needs_restore(std::uint32_t joaat, std::uint32_t count, std::uint64_t veh_lo,
                       std::uint64_t veh_hi) const noexcept;
    void mark_restored(std::uint64_t veh_lo, std::uint64_t veh_hi) noexcept;
    void clear_restored() noexcept;

private:
    std::array<VehicleTuneBaseline, kCapacity> entries_{};
    std::size_t size_ = 0;
    struct RestoredId {
        std::uint64_t lo = 0;
        std::uint64_t hi = 0;
    };
    std::array<RestoredId, kRestoredCap> restored_{};
    std::size_t restored_n_ = 0;
};

}  // namespace mt
