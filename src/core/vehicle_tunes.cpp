#include "core/vehicle_tunes.hpp"

#include <algorithm>
#include <cmath>

namespace mt {
namespace {

float reverse_torque_mult(float mult, const float* stock, std::size_t count) noexcept {
    float rev = 0.0f;
    float fwd = 0.0f;
    bool has_rev = false;
    bool has_fwd = false;
    for (std::size_t i = 0; i < count; ++i) {
        if (!has_rev && stock[i] < 0.0f) {
            rev = -stock[i];
            has_rev = true;
        }
        if (!has_fwd && stock[i] > 0.0f) {
            fwd = stock[i];
            has_fwd = true;
        }
    }
    if (!has_rev) return mult;  // motorcycles: gear 0 is 1st gear
    if (!has_fwd || rev <= 0.0f) return std::min(mult, 1.0f);
    return std::min({mult, 1.0f, fwd / rev});
}

bool real_ratios_monotonic(const float* real, std::size_t m) noexcept {
    if (m < 2u) return false;
    for (std::size_t i = 0; i + 1u < m; ++i) {
        if (real[i] <= 0.0f || real[i + 1u] <= 0.0f || real[i + 1u] >= real[i]) return false;
    }
    return true;
}

float eval_curve_raw(const tunes_data::TuneEntry& spec, float mph) noexcept {
    const std::size_t n = spec.curve_len;
    const std::size_t off = spec.curve_off;
    if (n == 0u || off + n > tunes_data::kCurves.size()) {
        const float vtop = std::max(70.0f, spec.target_top);
        const float clamped_v = std::clamp(mph, 0.0f, vtop);
        const float frac = (clamped_v / vtop) * (clamped_v / vtop);
        return spec.launch_mult + (spec.tq_scale - spec.launch_mult) * frac;
    }
    const auto* pts = &tunes_data::kCurves[off];
    if (mph <= pts[0].mph) return pts[0].mult;
    if (mph >= pts[n - 1u].mph) return pts[n - 1u].mult;
    for (std::size_t i = 0; i + 1u < n; ++i) {
        const float x0 = pts[i].mph;
        const float x1 = pts[i + 1u].mph;
        if (mph >= x0 && mph <= x1) {
            if (x1 <= x0) return pts[i + 1u].mult;
            const float f = (mph - x0) / (x1 - x0);
            return pts[i].mult + (pts[i + 1u].mult - pts[i].mult) * f;
        }
    }
    return pts[n - 1u].mult;
}

}  // namespace

const tunes_data::TuneEntry* find_vehicle_tune(std::uint32_t model_joaat) noexcept {
    if (model_joaat == 0u) return nullptr;
    std::size_t lo = 0;
    std::size_t hi = tunes_data::kTunes.size();
    while (lo < hi) {
        const std::size_t mid = lo + (hi - lo) / 2u;
        const std::uint32_t k = tunes_data::kTunes[mid].joaat;
        if (k == model_joaat) return &tunes_data::kTunes[mid];
        if (k < model_joaat) {
            lo = mid + 1u;
        } else {
            hi = mid;
        }
    }
    return nullptr;
}

std::size_t compute_tuned_ratios(const float* stock, std::size_t count, const tunes_data::TuneEntry& spec,
                                 float* out) noexcept {
    if (!stock || !out || count == 0u) return 0u;
    const std::size_t n = std::min(count, kMaxTuneGears);
    const float div = (spec.gear_scale > 0.0f && spec.gear_div > 0.0f) ? (spec.gear_scale * spec.gear_div) : 1.0f;

    std::array<std::size_t, kMaxTuneGears> fwd_idx{};
    std::size_t fwd_n = 0;
    for (std::size_t i = 0; i < n; ++i) {
        if (stock[i] < 0.0f) {
            out[i] = stock[i];  // reverse stays stock
        } else {
            out[i] = stock[i] / div;
            if (stock[i] > 0.0f) fwd_idx[fwd_n++] = i;
        }
    }

    const std::size_t m = spec.ratio_len;
    const std::size_t roff = spec.ratio_off;
    if (fwd_n < 2u || m < 2u || roff + m > tunes_data::kRatios.size()) return n;
    const float* real = &tunes_data::kRatios[roff];
    if (!real_ratios_monotonic(real, m)) return n;

    const float first_game = stock[fwd_idx[0]] / div;
    const float top_game = stock[fwd_idx[fwd_n - 1u]] / div;
    if (first_game <= top_game || top_game <= 0.0f) return n;
    const float spread = std::log(first_game / top_game);
    const float log0 = std::log(real[0] / real[m - 1u]);
    if (spread <= 0.0f || log0 <= 0.0f) return n;

    for (std::size_t k = 0; k < fwd_n; ++k) {
        const float pos = static_cast<float>(k) * static_cast<float>(m - 1u) / static_cast<float>(fwd_n - 1u);
        const std::size_t lo = std::min(static_cast<std::size_t>(pos), m - 2u);
        const float frac = pos - static_cast<float>(lo);
        const float l0 = std::log(real[lo] / real[m - 1u]);
        const float l1 = std::log(real[lo + 1u] / real[m - 1u]);
        const float shape = (l0 + (l1 - l0) * frac) / log0;
        out[fwd_idx[k]] = top_game * std::exp(spread * shape);
    }
    return n;
}

float eval_tune_torque_mult(const tunes_data::TuneEntry& spec, float mph, const float* stock_ratios, std::size_t count,
                            bool in_gear_zero) noexcept {
    const float safe_mph = std::isfinite(mph) ? std::max(0.0f, mph) : 0.0f;
    float mult = eval_curve_raw(spec, safe_mph);
    if (!std::isfinite(mult) || mult <= 0.0f) mult = 1.0f;
    if (in_gear_zero && stock_ratios && count > 0u) {
        mult = reverse_torque_mult(mult, stock_ratios, std::min(count, kMaxTuneGears));
    }
    return mult;
}

bool tune_baseline_valid(const float* ratios, std::size_t count, float torque) noexcept {
    if (!ratios || count == 0u || count > kMaxTuneGears) return false;
    if (!std::isfinite(torque) || torque <= 1.0f || torque >= 10000.0f) return false;
    for (std::size_t i = 0; i < count; ++i) {
        const float a = std::fabs(ratios[i]);
        if (!std::isfinite(a) || a <= 0.1f || a >= 20.0f) return false;
    }
    return true;
}

const VehicleTuneBaseline* VehicleTuneCache::find(std::uint32_t joaat, std::uint32_t count) const noexcept {
    for (std::size_t i = 0; i < size_; ++i) {
        if (entries_[i].joaat == joaat && (count == 0u || entries_[i].count == count)) return &entries_[i];
    }
    return nullptr;
}

const VehicleTuneBaseline* VehicleTuneCache::record_or_get(std::uint32_t joaat, const float* ratios, std::size_t count,
                                                           float torque) noexcept {
    const auto count_u32 = static_cast<std::uint32_t>(count);
    if (const auto* existing = find(joaat, count_u32)) return existing;
    if (joaat == 0u || !tune_baseline_valid(ratios, count, torque) || size_ >= kCapacity) return nullptr;
    VehicleTuneBaseline& dst = entries_[size_++];
    dst = VehicleTuneBaseline{};
    dst.joaat = joaat;
    dst.count = count_u32;
    for (std::size_t i = 0; i < count; ++i) dst.stock_ratios[i] = ratios[i];
    dst.stock_tq = torque;
    return &dst;
}

void VehicleTuneCache::mark_tuned(std::uint32_t joaat, std::uint32_t count) noexcept {
    for (std::size_t i = 0; i < size_; ++i) {
        if (entries_[i].joaat == joaat && (count == 0u || entries_[i].count == count)) {
            entries_[i].tuned_this_session = true;
            restored_n_ = 0;
            return;
        }
    }
}

bool VehicleTuneCache::needs_restore(std::uint32_t joaat, std::uint32_t count, std::uint64_t veh_lo,
                                     std::uint64_t veh_hi) const noexcept {
    const auto* base = find(joaat, count);
    if (!base || !base->tuned_this_session) return false;
    for (std::size_t i = 0; i < restored_n_; ++i) {
        if (restored_[i].lo == veh_lo && restored_[i].hi == veh_hi) return false;
    }
    return true;
}

void VehicleTuneCache::mark_restored(std::uint64_t veh_lo, std::uint64_t veh_hi) noexcept {
    for (std::size_t i = 0; i < restored_n_; ++i) {
        if (restored_[i].lo == veh_lo && restored_[i].hi == veh_hi) return;
    }
    if (restored_n_ < kRestoredCap) {
        restored_[restored_n_++] = {veh_lo, veh_hi};
    } else {
        restored_[0] = {veh_lo, veh_hi};
    }
}

void VehicleTuneCache::clear_restored() noexcept {
    restored_n_ = 0;
}

}  // namespace mt
