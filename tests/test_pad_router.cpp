#include <doctest/doctest.h>

#include "core/game_profile.hpp"
#include "core/pad.hpp"
#include "core/pad_router.hpp"

using namespace mt;

TEST_CASE("PadOwnerTracker claims, rejects concurrent idle pad, and hands off after quiet timeout") {
    PadOwnerTracker tracker;
    CHECK(tracker.claim(0u, 100u, true) == PadClaimStatus::Rejected);
    CHECK(tracker.claim(0x10u, 100u, false) == PadClaimStatus::Switched);
    CHECK(tracker.claim(0x10u, 200u, true) == PadClaimStatus::Kept);
    // Second pad rejected while owner is active and recent.
    CHECK(tracker.claim(0x20u, 500u, true) == PadClaimStatus::Rejected);
    // Second pad rejected while owner is still seen passively (idle) if second pad is also idle.
    CHECK(tracker.claim(0x10u, 1300u, false) == PadClaimStatus::Kept);
    CHECK(tracker.claim(0x20u, 1300u, false) == PadClaimStatus::Rejected);
    // Second pad claims ownership when it sends active input after owner has been idle >= 1000 ms.
    CHECK(tracker.claim(0x20u, 1300u, true) == PadClaimStatus::Switched);
    // Owner gone (>= 1000 ms since seen) lets even passive input take over.
    CHECK(tracker.claim(0x30u, 2400u, false) == PadClaimStatus::Switched);
    tracker.reset();
    CHECK(tracker.claim(0x40u, 2500u, false) == PadClaimStatus::Switched);
}

TEST_CASE("build_pad_shift_dispatch and apply_pad_shift_output route car and plane states") {
    SharedState s;
    s.in_vehicle.store(static_cast<std::int8_t>(InVehicle::Yes));
    s.probe_seen_ms.store(1000u);
    s.player.store(0x1234u);
    s.player_seen_ms.store(1000u);
    s.manual.store(true);
    s.gauge_ready.store(true);

    const PadShiftDispatch d = build_pad_shift_dispatch(s, 1050u);
    CHECK_FALSE(d.in_plane);
    CHECK(d.ctx.driving);
    CHECK(d.ctx.manual);
    CHECK(d.ctx.gauge);

    ShiftOutput o{};
    o.shift = 1;
    o.park = true;
    o.clutch = true;
    o.gauge_toggled = true;
    apply_pad_shift_output(s, o, false, true, button::kDown, button::kDown, 1050u, true);
    CHECK(s.pending.load() == 1);
    CHECK(s.park_req.load());
    CHECK(s.pad_clutch.load());
    CHECK(s.hands_off_held.load());
    CHECK(s.hands_off_since_ms.load() == 1050u);
    CHECK(s.current_gauge_mode() == GaugeMode::GearOnly);

    // Plane hold mode redirects toggle & shift requests to plane channels.
    s.in_plane.store(true);
    s.live_plane_throttle_hold.store(true);
    s.plane_hold_active.store(true);
    const PadShiftDispatch pd = build_pad_shift_dispatch(s, 1060u);
    CHECK(pd.in_plane);
    CHECK(pd.ctx.manual);
    ShiftOutput po{};
    po.toggled = true;
    po.shift = -1;
    apply_pad_shift_output(s, po, true, true, 0u, button::kDown, 1060u, true);
    CHECK(s.plane_toggle_req.load());
    CHECK(s.plane_step_req.load() == -1);
    CHECK_FALSE(s.pad_clutch.load());
}

TEST_CASE("should_hold_parked_handbrake requires active manual/real-auto revving or launch staging") {
    SharedState s;
    s.input_ready.store(true);
    s.manual.store(true);
    s.in_vehicle.store(static_cast<std::int8_t>(InVehicle::Yes));
    s.is_driver.store(true);
    s.probe_seen_ms.store(1000u);
    s.parked.store(true);
    s.rt.store(0.0f);
    CHECK_FALSE(should_hold_parked_handbrake(s, 1050u, false));
    s.rt.store(0.5f);
    CHECK(should_hold_parked_handbrake(s, 1050u, false));
    CHECK_FALSE(should_hold_parked_handbrake(s, 1050u, true));
    s.in_service_menu.store(true);
    CHECK_FALSE(should_hold_parked_handbrake(s, 1050u, false));
}

TEST_CASE("route_pad_triggers yields to keyboard pedals, applies rev-limiter cut, and floors plane throttle") {
    SharedState s;
    s.input_ready.store(true);
    s.manual.store(true);
    s.in_vehicle.store(static_cast<std::int8_t>(InVehicle::Yes));
    s.is_driver.store(true);
    s.probe_seen_ms.store(1000u);
    s.player.store(0x1111u);
    s.player_seen_ms.store(1000u);

    // Keyboard pedal driving with untouched triggers yields cleanly.
    s.kb_gas.store(0.8f);
    const PadTriggerResult y = route_pad_triggers(s, 1050u, 0, 0);
    CHECK(y.remapped);
    CHECK(y.kb_yield);

    // Active RT gets rev-limiter cut applied.
    s.kb_gas.store(0.0f);
    s.limiter_throttle_cut.store(0.5f);
    const PadTriggerResult cut = route_pad_triggers(s, 1050u, 0, 20000);
    CHECK(cut.remapped);
    CHECK_FALSE(cut.kb_yield);
    CHECK(cut.rt == 10000);

    // Plane throttle floor lifts low RT.
    s.in_plane.store(true);
    s.plane_hold_active.store(true);
    s.plane_hold_level.store(0.6f);
    CHECK(apply_plane_throttle_floor(s, 1050u, 0.2f) == doctest::Approx(0.6f));
    CHECK(apply_plane_throttle_floor(s, 1050u, 0.8f) == doctest::Approx(0.8f));

    // Flat ground: Neutral and Clutch-In stay at 0% RT (zero sliding, pure idle RPM).
    s.in_plane.store(false);
    s.limiter_throttle_cut.store(0.0f);
    s.on_slope.store(false);
    s.road_speed.store(0.1f);
    s.clutch.store(true);
    const PadTriggerResult flat_cl = route_pad_triggers(s, 1050u, 0, 0);
    CHECK(flat_cl.remapped);
    CHECK(flat_cl.rt == 0);
    s.clutch.store(false);
    s.neutral_gear.store(true);
    const PadTriggerResult flat_neu = route_pad_triggers(s, 1050u, 0, 0);
    CHECK(flat_neu.remapped);
    CHECK(flat_neu.rt == 0);

    // Genuine slope at standstill (<= 0.85 m/s): sends standstill-release nudge identically for
    // Neutral and Clutch-In, then drops straight back to 0% RT once rolling (> 0.85 m/s).
    s.on_slope.store(true);
    const PadTriggerResult hill_neu = route_pad_triggers(s, 1050u, 0, 0);
    CHECK(hill_neu.rt == kClutchCoastRt);
    s.road_speed.store(1.0f);
    const PadTriggerResult hill_roll = route_pad_triggers(s, 1050u, 0, 0);
    CHECK(hill_roll.rt == 0);

    // Rolling backwards in Neutral or Manual Clutch-In with RT mashed suppresses full pad RT
    // (zero braking), while keeping standstill release nudge at <= 0.85 m/s on slopes.
    s.forward_speed_valid.store(true);
    s.forward_speed.store(-1.2f);
    const PadTriggerResult bwd_rev = route_pad_triggers(s, 1050u, 0, 32767);
    CHECK(bwd_rev.rt == 0);
    CHECK(bwd_rev.lt == 0);
    s.road_speed.store(0.25f);
    s.forward_speed.store(-0.25f);
    const PadTriggerResult bwd_slow_rev = route_pad_triggers(s, 1050u, 0, 32767);
    CHECK(bwd_slow_rev.rt == kClutchCoastRt);
    CHECK(bwd_slow_rev.lt == 0);
    // Neutral revving on a slope never holds the RB handbrake button.
    s.rt.store(1.0f);
    CHECK_FALSE(should_hold_parked_handbrake(s, 1050u, false));
    s.on_slope.store(false);
    CHECK(should_hold_parked_handbrake(s, 1050u, false));
    s.rt.store(0.0f);

    // Rolling forwards in Neutral with RT mashed passes RT through normally.
    s.road_speed.store(1.2f);
    s.forward_speed.store(1.2f);
    const PadTriggerResult fwd_rev = route_pad_triggers(s, 1050u, 0, 32767);
    CHECK(fwd_rev.rt == 32767);

    // TCS / Drift Assist throttle cut trims pad RT directly (matching DriveLab pad_assist.h).
    s.neutral_gear.store(false);
    s.assist_throttle_cut.store(0.5f);
    const PadTriggerResult tcs_trim = route_pad_triggers(s, 1050u, 0, 32767);
    CHECK(tcs_trim.rt == static_cast<std::int16_t>(0.5f * 32767.0f + 0.5f));
}

TEST_CASE("GameProfile table locates build 1.0.2.1 and rejects unknown builds") {
    const GameProfile* p = find_game_profile(TargetImageKey{"1.0.2.1", 0x0B000000u, 0x12345678u});
    REQUIRE(p != nullptr);
    CHECK(p->gearbox_update_rva == game::kGearboxUpdateRva);
    CHECK(p->gb_final_drive == game::gearbox::kFinalDrive);
    CHECK(find_game_profile(TargetImageKey{"9.9.9.9", 0u, 0u}) == nullptr);
    CHECK(find_game_profile(TargetImageKey{"", 0u, 0u}) == nullptr);
}
