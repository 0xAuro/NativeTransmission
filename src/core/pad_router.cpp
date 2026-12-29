#include "core/pad_router.hpp"

#include <algorithm>
#include <cmath>

namespace mt {
namespace {
constexpr auto kRelaxed = std::memory_order_relaxed;

float compute_pad_throttle_cap(const SharedState& s) noexcept {
    const float kb_cap = s.kb_soft_active.load(kRelaxed) ? std::clamp(s.kb_throttle_cap.load(), 0.0f, 1.0f) : 1.0f;
    const float lc_cut = s.launch_throttle_cut.load();
    const float lc_cap = (lc_cut > 0.001f) ? std::clamp(1.0f - lc_cut, 0.0f, 1.0f) : 1.0f;
    const float assist_cut = s.assist_throttle_cut.load();
    const float assist_cap = (assist_cut > 0.001f) ? std::clamp(1.0f - assist_cut, 0.0f, 1.0f) : 1.0f;
    return std::min({kb_cap, lc_cap, assist_cap});
}
}  // namespace

void PadOwnerTracker::reset() noexcept {
    owner_.store(0u, kRelaxed);
    seen_ms_.store(0u, kRelaxed);
    active_seen_ms_.store(0u, kRelaxed);
}

PadClaimStatus PadOwnerTracker::claim(std::uintptr_t id, std::uint64_t now_ms, bool active,
                                      std::uint64_t quiet_ms) noexcept {
    if (id == 0u) return PadClaimStatus::Rejected;
    std::uintptr_t owner = owner_.load(kRelaxed);
    PadClaimStatus status = PadClaimStatus::Kept;
    if (owner != id) {
        const std::uint64_t seen = seen_ms_.load(kRelaxed);
        const std::uint64_t active_seen = active_seen_ms_.load(kRelaxed);
        const bool owner_gone = owner == 0u || (now_ms >= seen && now_ms - seen >= quiet_ms);
        const bool owner_idle =
            active && (active_seen == 0u || (now_ms >= active_seen && now_ms - active_seen >= quiet_ms));
        if (!owner_gone && !owner_idle) return PadClaimStatus::Rejected;
        if (!owner_.compare_exchange_strong(owner, id, kRelaxed)) {
            if (owner_.load(kRelaxed) != id) return PadClaimStatus::Rejected;
        }
        status = PadClaimStatus::Switched;
    }
    seen_ms_.store(now_ms, kRelaxed);
    if (active) active_seen_ms_.store(now_ms, kRelaxed);
    return status;
}

PadShiftDispatch build_pad_shift_dispatch(const SharedState& s, std::uint64_t now_ms) noexcept {
    const bool paused = s.is_paused(now_ms);
    const bool driving = !paused && s.driving(now_ms);
    const bool live_in_car = !paused && s.vehicle() == InVehicle::Yes && s.probe_fresh(now_ms);
    const bool clutch_bypass = s.live_auto_clutch_when_armed.load(kRelaxed) && s.ped_armed.load(kRelaxed);
    const bool suppressed = s.phone_open.load(kRelaxed) || s.in_struggle.load(kRelaxed) ||
                            s.in_service_menu.load(kRelaxed) || !s.is_driver.load(kRelaxed);
    const bool in_plane =
        s.in_plane.load(kRelaxed) && s.live_plane_throttle_hold.load(kRelaxed) && !paused && !suppressed;
    const bool shift_active = in_plane ? s.plane_hold_active.load(kRelaxed)
                                       : (s.manual.load(kRelaxed) || s.current_drive_mode() == DriveMode::RealAuto);
    const bool temp_manual =
        !in_plane && s.current_drive_mode() == DriveMode::Stock && s.live_auto_temp_manual.load(kRelaxed);
    return {ShiftContext{in_plane || driving || live_in_car,
                         !in_plane && is_in_car(s.vehicle(), driving) && (driving || live_in_car), shift_active,
                         !in_plane && s.gauge_ready.load(kRelaxed), !in_plane && clutch_bypass, suppressed, temp_manual,
                         !in_plane && s.manual.load(kRelaxed)},
            in_plane};
}

void apply_pad_shift_output(SharedState& s, const ShiftOutput& o, bool in_plane, bool pad_shifts, std::uint32_t raw,
                            std::uint32_t hands_off_mask, std::uint64_t now_ms, bool allow_gauge_cycle) noexcept {
    if (in_plane) {
        if (o.toggled) s.plane_toggle_req.store(true, kRelaxed);
        if (o.shift != 0) s.plane_step_req.fetch_add(o.shift, kRelaxed);
        s.gauge_prompt.store(false, kRelaxed);
        s.mode_switch_prompt.store(false, kRelaxed);
        if (pad_shifts) s.set_pad_clutch(false);
        return;
    }
    if (o.toggled) s.toggle();
    if (o.gauge_toggled && allow_gauge_cycle) {
        s.cycle_gauge_mode();
    }
    const bool hands_off_now = hands_off_mask != 0u && (raw & hands_off_mask) != 0u;
    const bool was_hands_off = s.hands_off_held.exchange(hands_off_now, kRelaxed);
    if (hands_off_now && !was_hands_off) {
        s.hands_off_since_ms.store(now_ms, kRelaxed);
    }
    s.gauge_prompt.store(o.gauge_prompt, kRelaxed);
    s.mode_switch_prompt.store(o.mode_switch_prompt, kRelaxed);
    if (o.park) s.park_req.store(true, kRelaxed);
    if (o.shift != 0) s.pending.fetch_add(o.shift, kRelaxed);
    if (pad_shifts) s.set_pad_clutch(o.clutch);
}

bool should_hold_parked_handbrake(const SharedState& s, std::uint64_t now_ms, bool hands_off_held) noexcept {
    if (hands_off_held || !s.input_ready.load(kRelaxed) || s.is_paused(now_ms)) return false;
    if (!s.manual.load(kRelaxed) && s.current_drive_mode() != DriveMode::RealAuto) return false;
    const bool hold_hb_pad =
        s.launch_staged.load(kRelaxed) ||
        ((s.parked.load(kRelaxed) ||
          (s.neutral_gear.load(kRelaxed) && !s.on_slope.load(kRelaxed) && s.road_speed.load() <= 0.35f)) &&
         s.driver_gas() >= 0.05f);
    if (!hold_hb_pad) return false;
    return s.vehicle() == InVehicle::Yes && s.is_driver.load(kRelaxed) && s.probe_fresh(now_ms) &&
           !s.screen_hidden.load(kRelaxed) && !s.phone_open.load(kRelaxed) && !s.in_service_menu.load(kRelaxed);
}

PadTriggerResult route_pad_triggers(const SharedState& s, std::uint64_t now_ms, std::int16_t raw_lt,
                                    std::int16_t raw_rt) noexcept {
    PadTriggerResult res{};
    const bool paused = s.is_paused(now_ms);
    const bool in_menu_or_shop = s.in_service_menu.load(kRelaxed) || !s.is_driver.load(kRelaxed);
    const bool remap =
        s.input_ready.load(kRelaxed) && (s.manual.load(kRelaxed) || s.current_drive_mode() == DriveMode::RealAuto) &&
        !paused && !in_menu_or_shop &&
        (s.driving(now_ms) || (s.vehicle() == InVehicle::Yes && s.probe_fresh(now_ms))) && s.vehicle() != InVehicle::No;
    if (!remap) return res;

    res.remapped = true;
    const bool kb_pedal_active = s.kb_gas.load() >= 0.05f || s.kb_brake.load() > kBrakeCancelNorm;
    if (kb_pedal_active && raw_lt == 0 && raw_rt == 0) {
        res.kb_yield = true;
        return res;
    }

    const bool in_rev = s.in_reverse.load(kRelaxed);
    const bool parked = s.parked.load(kRelaxed);
    const bool stalled = s.stalled.load(kRelaxed);
    const float speed = s.road_speed.load();
    const bool launch_staged = s.launch_staged.load(kRelaxed);
    const bool user_hb = s.user_handbrake.load(kRelaxed);
    const bool clutch_held = s.clutch.load(kRelaxed);
    const bool neutral_held = s.neutral_gear.load(kRelaxed);
    const bool clutch_or_neutral = clutch_held || neutral_held;
    const float throttle_cap = compute_pad_throttle_cap(s);
    const std::int16_t creep = compute_creep_trigger(
        s.live_idle_creep.load(kRelaxed) && !stalled && !kb_pedal_active && !launch_staged && !user_hb,
        clutch_or_neutral, raw_lt, speed, s.creep_target_ms.load(), s.creep_torque_scale.load(), parked,
        s.live_creep_strength.load());
    const std::optional<float> signed_fwd = s.signed_forward_speed();
    const bool rolling_bwd = signed_fwd.has_value() && *signed_fwd < -0.05f;
    // While rolling backwards in Neutral or Manual Clutch-In, RAGE treats RT > 0 as the foot brake.
    // Suppress pad RT so free-rev blips never slow the car; vehicle_probe drives engine RPM directly.
    const bool suppress_bwd_rev_brake = clutch_or_neutral && !parked && !in_rev && !launch_staged &&
                                        raw_lt <= kBrakeCancelRawLt && raw_rt > kBrakeCancelRawLt && rolling_bwd;
    const std::int16_t pad_raw_rt = suppress_bwd_rev_brake ? std::int16_t{0} : raw_rt;
    // Release RAGE's standstill auto-brake on genuine hills (|fwd_z| >= 0.044) while stopped or
    // starting to roll (<= 0.85 m/s) in Neutral or Clutch-In. Keep coast_nudge active even while
    // suppress_bwd_rev_brake zeroes full RT so tapping RT never drops res.rt to 0 and re-engages
    // RAGE's standstill brake. Flat ground stays at 0% RT with zero ice-sliding.
    const bool coast_nudge = clutch_or_neutral && s.on_slope.load(kRelaxed) && speed <= 0.85f;
    const TriggerOut routed = route_manual_triggers(
        raw_lt, pad_raw_rt, in_rev, speed, creep, parked, coast_nudge && !launch_staged, signed_fwd,
        s.burnout_active.load(kRelaxed) && !launch_staged, s.uses_reverse_gear(), throttle_cap);
    res.lt = routed.lt;
    res.rt = routed.rt;
    if (s.manual.load(kRelaxed) && !parked && !stalled && !in_rev && !rolling_bwd && raw_lt <= kBrakeCancelRawLt &&
        throttle_cap > 0.99f) {
        const float ret_floor = std::clamp(s.rev_retention_floor.load(), 0.0f, 0.38f);
        if (ret_floor > 0.001f) {
            const auto floor_rt = static_cast<std::int16_t>(std::lround(ret_floor * 32767.0f));
            res.rt = std::max(res.rt, floor_rt);
        }
    }
    const float lim_cut = s.limiter_throttle_cut.load();
    if (lim_cut > 0.001f && res.rt > 0) {
        res.rt = static_cast<std::int16_t>(static_cast<float>(res.rt) * std::clamp(1.0f - lim_cut, 0.0f, 1.0f));
    }
    return res;
}

float apply_plane_throttle_floor(const SharedState& s, std::uint64_t now_ms, float current_rt) noexcept {
    const bool paused = s.is_paused(now_ms);
    const bool in_menu_or_shop = s.in_service_menu.load(kRelaxed) || !s.is_driver.load(kRelaxed);
    if (!paused && !in_menu_or_shop && s.input_ready.load(kRelaxed) && s.in_plane.load(kRelaxed) &&
        s.plane_hold_active.load(kRelaxed)) {
        const float hold = std::clamp(s.plane_hold_level.load(), 0.0f, 1.0f);
        if (current_rt < hold) return hold;
    }
    return current_rt;
}

}  // namespace mt
