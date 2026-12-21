#include <doctest/doctest.h>

#include "core/shared_state.hpp"

using namespace mt;

TEST_CASE("in a vehicle means seated and not on foot; getting in or out is not") {
    CHECK(in_vehicle_from(true, false) == InVehicle::Yes);
    CHECK(in_vehicle_from(false, true) == InVehicle::No);
    CHECK(in_vehicle_from(false, false) == InVehicle::No);  // climbing in or out (S4)
    CHECK(in_vehicle_from(true, true) == InVehicle::No);
}

TEST_CASE("the gauge shows while driving, not over a loading screen or a fade-out") {
    CHECK(gauge_shown(true, false));
    CHECK_FALSE(gauge_shown(true, true));
    CHECK_FALSE(gauge_shown(false, false));
    CHECK_FALSE(gauge_shown(false, true));
}

TEST_CASE("driving needs a recent player gearbox and no 'on foot' from the game") {
    CHECK(is_driving(InVehicle::Yes, 0x1000, 1000, 1100));
    CHECK(is_driving(InVehicle::Unknown, 0x1000, 1000, 1100));  // no probe: throttle-only, as Manual-6
    CHECK_FALSE(is_driving(InVehicle::No, 0x1000, 1000, 1100));
    CHECK_FALSE(is_driving(InVehicle::Yes, 0, 1000, 1100));
    CHECK_FALSE(is_driving(InVehicle::Yes, 0x1000, 1000, 1000 + kPlayerFreshMs));
    CHECK(is_driving(InVehicle::Yes, 0x1000, 1000, 1000 + kPlayerFreshMs - 1));
    CHECK_FALSE(is_driving(InVehicle::Yes, 0x1000, 1200, 1100));  // seen "later" than now: not trusted
}

TEST_CASE("in a car for the clutch: the game's word, else driving") {
    CHECK(is_in_car(InVehicle::Yes, false));
    CHECK_FALSE(is_in_car(InVehicle::No, true));
    CHECK(is_in_car(InVehicle::Unknown, true));
    CHECK_FALSE(is_in_car(InVehicle::Unknown, false));
}

TEST_CASE("the clutch only replaces drive states the game uses") {
    for (int s = 0; s <= 4; ++s) CHECK(clutch_may_replace(s));
    CHECK_FALSE(clutch_may_replace(-1));
    CHECK_FALSE(clutch_may_replace(5));
}

TEST_CASE("the switch flips manual and forgets the held gear and pending shifts") {
    SharedState s;
    s.held = 3;
    s.pending = 2;
    s.toggle();
    CHECK(s.manual);
    CHECK(s.held == -1);
    CHECK(s.pending == 0);
    CHECK(s.toggles == 1u);
    s.toggle();
    CHECK_FALSE(s.manual);
}

TEST_CASE("a new player car starts from its own gear and preserves Park in manual mode") {
    SharedState s;
    s.held = 4;
    s.pending = -1;
    s.manual = true;
    s.parked = true;
    s.new_player(0x2000);
    CHECK(s.player == 0x2000u);
    CHECK(s.held == -1);
    CHECK(s.pending == 0);
    CHECK(s.parked);
    CHECK(s.players_found == 1u);

    // In automatic mode, new_player clears Park.
    s.manual = false;
    s.new_player(0x3000);
    CHECK_FALSE(s.parked);
}

TEST_CASE("toggling into manual while seated with engine off engages Park only before engine has run") {
    SharedState s;
    s.in_vehicle = static_cast<std::int8_t>(InVehicle::Yes);
    s.engine_running = false;
    s.veh_engine_was_on = false;
    s.manual = false;
    s.toggle();
    CHECK(s.manual);
    CHECK(s.parked);
    CHECK(s.gear == -2);

    // Toggling back to auto clears Park.
    s.toggle();
    CHECK_FALSE(s.manual);
    CHECK_FALSE(s.parked);

    // If the engine already ran in this car (e.g. user manually turned it off while seated),
    // toggling to manual does not force Park.
    s.veh_engine_was_on = true;
    s.gear = 2;
    s.toggle();
    CHECK(s.manual);
    CHECK_FALSE(s.parked);
    CHECK(s.gear == 2);
}

TEST_CASE("exiting a vehicle in manual mode shifts into Park and clears stale reverse/shift/player state") {
    SharedState s;
    s.manual = true;
    s.player = 0x1000;
    s.held = 0;
    s.in_reverse = true;
    s.clutch = true;
    s.stalled = true;
    s.pending = -2;
    const auto seq_before = s.player_reset_seq.load();
    s.on_exit_vehicle();
    CHECK(s.parked);
    CHECK(s.player == 0u);
    CHECK(s.player_reset_seq.load() == seq_before + 1u);
    CHECK_FALSE(s.in_reverse);
    CHECK_FALSE(s.clutch);
    CHECK_FALSE(s.stalled);
    CHECK(s.held == -1);
    CHECK(s.pending == 0);

    // In automatic mode, exiting does not engage Park.
    s.manual = false;
    s.in_reverse = true;
    s.on_exit_vehicle();
    CHECK_FALSE(s.parked);
    CHECK_FALSE(s.in_reverse);
}

TEST_CASE("AtomicFloat round-trips") {
    AtomicFloat f;
    f.store(0.42f);
    CHECK(f.load() == 0.42f);
}

TEST_CASE("the gauge stays hidden while the player has switched it off") {
    CHECK_FALSE(gauge_shown(true, false, false));
    CHECK(gauge_shown(true, false, true));
}

TEST_CASE("gauge mode cycles Full -> GearOnly -> Off -> Full") {
    SharedState s;
    CHECK(s.current_gauge_mode() == GaugeMode::Full);
    s.cycle_gauge_mode();
    CHECK(s.current_gauge_mode() == GaugeMode::GearOnly);
    s.cycle_gauge_mode();
    CHECK(s.current_gauge_mode() == GaugeMode::Off);
    s.cycle_gauge_mode();
    CHECK(s.current_gauge_mode() == GaugeMode::Full);
}

TEST_CASE("manual trigger routing suppresses brake-as-reverse in forward gears and swaps in reverse") {
    // Forward gear, moving: pass through unchanged.
    CHECK(route_manual_triggers(20000, 0, false, 5.0f) == TriggerOut{20000, 0});
    CHECK(route_manual_triggers(0, 15000, false, 5.0f) == TriggerOut{0, 15000});

    // Forward gear, stopped: suppress LT so game does not trigger reverse lights / revving.
    CHECK(route_manual_triggers(32767, 0, false, 0.0f) == TriggerOut{0, 0});
    CHECK(route_manual_triggers(32767, 0, false, kStoppedSpeedMs) == TriggerOut{0, 0});
    CHECK(route_manual_triggers(0, 18000, false, 0.0f) == TriggerOut{0, 18000});

    // Reverse gear, moving backward: RT drives reverse (sent as LT), LT brakes (sent as RT).
    CHECK(route_manual_triggers(0, 25000, true, 4.0f) == TriggerOut{25000, 0});
    CHECK(route_manual_triggers(0, 0, true, 4.0f) == TriggerOut{kReverseLightLt, 0});
    CHECK(route_manual_triggers(20000, 0, true, 4.0f) == TriggerOut{0, 20000});

    // Reverse gear, stopped: reverse lights stay lit (softer floor when braking); LT never fights forward.
    CHECK(route_manual_triggers(0, 25000, true, 0.0f) == TriggerOut{25000, 0});
    CHECK(route_manual_triggers(0, 0, true, 0.0f) == TriggerOut{kReverseLightLt, 0});
    CHECK(route_manual_triggers(32767, 0, true, 0.0f) == TriggerOut{kReverseLightBrakeLt, 0});
    CHECK(route_manual_triggers(32767, 0, true, kStoppedSpeedMs) == TriggerOut{kReverseLightBrakeLt, 0});
}

TEST_CASE("idle creep tapers with speed, scales by torque, and cancels on brake or clutch") {
    // At rest in 1st gear: full creep trigger.
    const auto full = compute_creep_trigger(true, false, 0, 0.0f, kCreepFirstMs, 1.0f);
    CHECK(full == kCreepMaxTrigger);

    // Higher gear (lower torque_scale): gentler creep trigger.
    const auto high = compute_creep_trigger(true, false, 0, 0.0f, kCreepFirstMs * 1.5f, 0.5f);
    CHECK(high < full);
    CHECK(high > 0);

    // Tapers to 0 at target speed.
    CHECK(compute_creep_trigger(true, false, 0, kCreepFirstMs * 0.5f, kCreepFirstMs, 1.0f) == kCreepMaxTrigger / 2);
    CHECK(compute_creep_trigger(true, false, 0, kCreepFirstMs, kCreepFirstMs, 1.0f) == 0);

    // Cancels immediately on disabled, clutch held, or brake pressed.
    CHECK(compute_creep_trigger(false, false, 0, 0.0f, kCreepFirstMs, 1.0f) == 0);
    CHECK(compute_creep_trigger(true, true, 0, 0.0f, kCreepFirstMs, 1.0f) == 0);
    CHECK(compute_creep_trigger(true, false, 2000, 0.0f, kCreepFirstMs, 1.0f) == 0);

    // Routed into RT in forward gear and LT in reverse gear.
    CHECK(route_manual_triggers(0, 0, false, 0.0f, full) == TriggerOut{0, full});
    CHECK(route_manual_triggers(0, 0, true, 0.0f, full) == TriggerOut{full, 0});

    // Park (P): disables creep completely, suppresses LT (no reversal), lets RT rev freely.
    CHECK(compute_creep_trigger(true, false, 0, 0.0f, kCreepFirstMs, 1.0f, true) == 0);
    CHECK(route_manual_triggers(0, 0, false, 0.0f, full, true) == TriggerOut{0, 0});
    CHECK(route_manual_triggers(0, 22000, false, 0.0f, 0, true) == TriggerOut{0, 22000});
    CHECK(route_manual_triggers(32767, 0, false, 0.0f, 0, true) == TriggerOut{0, 0});
    CHECK(route_manual_triggers(32767, 22000, false, 0.0f, 0, true) == TriggerOut{0, 22000});

    // Clutch coast nudge: releases standstill auto-brake on slopes when off brakes, cancels on LT.
    CHECK(route_manual_triggers(0, 0, false, 0.0f, 0, false, true) == TriggerOut{0, kClutchCoastRt});
    CHECK(route_manual_triggers(0, 18000, false, 0.0f, 0, false, true) == TriggerOut{0, 18000});
    CHECK(route_manual_triggers(32767, 0, false, 0.0f, 0, false, true) == TriggerOut{0, 0});
}

TEST_CASE("engine damage respects redline grace period, smooth cooldown, reverse slam, and safe floor") {
    float timer = 0.0f;
    // Brief redline inside grace period causes no damage.
    CHECK(compute_redline_damage_hp(true, 1.0f, 6900.0f, 7000.0f, 1.0f, timer) == 0.0f);
    CHECK(timer == doctest::Approx(1.0f));
    // Brief dip below redline decays smoothly rather than hard-resetting on a limiter bounce.
    CHECK(compute_redline_damage_hp(true, 1.0f, 5000.0f, 7000.0f, 0.25f, timer) == 0.0f);
    CHECK(timer == doctest::Approx(0.5f));
    // Longer lift-off cools the timer all the way back to 0.
    CHECK(compute_redline_damage_hp(true, 1.0f, 5000.0f, 7000.0f, 0.5f, timer) == 0.0f);
    CHECK(timer == 0.0f);
    // Sustained redline past grace deals light scaled wear (normalized 0.0..1.0 health).
    CHECK(compute_redline_damage_hp(true, 1.0f, 6900.0f, 7000.0f, kRedlineGraceSec, timer) == 0.0f);
    const float wear1 = compute_redline_damage_hp(true, 1.0f, 6900.0f, 7000.0f, 1.0f, timer);
    CHECK(wear1 == doctest::Approx(kRedlineBasePerSec));
    const float wear2 = compute_redline_damage_hp(true, 2.0f, 6900.0f, 7000.0f, 1.0f, timer);
    CHECK(wear2 == doctest::Approx(kRedlineBasePerSec * 2.0f));
    // Disabled toggle causes 0 damage and resets timer.
    CHECK(compute_redline_damage_hp(false, 1.0f, 7000.0f, 7000.0f, 2.0f, timer) == 0.0f);
    CHECK(timer == 0.0f);
    // Moving forward -> Reverse slam deals speed-scaled damage above ~5 mph, none when stopped/crawling.
    CHECK(compute_reverse_slam_damage_hp(true, 1.0f, 0.0f) == 0.0f);
    CHECK(compute_reverse_slam_damage_hp(true, 1.0f, kReverseShiftDamageSpeedMs) == 0.0f);
    CHECK(compute_reverse_slam_damage_hp(false, 1.0f, 15.0f) == 0.0f);
    const float slam_slow = compute_reverse_slam_damage_hp(true, 1.0f, 5.0f);
    const float slam_fast = compute_reverse_slam_damage_hp(true, 1.0f, 20.0f);
    CHECK(slam_slow > 0.0f);
    CHECK(slam_fast > slam_slow);
    CHECK(compute_reverse_slam_damage_hp(true, 2.0f, 5.0f) == doctest::Approx(slam_slow * 2.0f));
    // Floor prevents engine wear from dropping health below kEngineDamageFloor (0.10 = 10%).
    CHECK(apply_engine_damage_floor(0.80f, 0.05f) == doctest::Approx(0.75f));
    CHECK(apply_engine_damage_floor(0.12f, 0.05f) == doctest::Approx(kEngineDamageFloor));
    CHECK(apply_engine_damage_floor(0.05f, 0.02f) == doctest::Approx(0.05f));
}

TEST_CASE("creep_strength scales creep trigger and clamps safely") {
    const auto base = compute_creep_trigger(true, false, 0, 0.0f, kCreepFirstMs, 1.0f, false, 1.0f);
    const auto half = compute_creep_trigger(true, false, 0, 0.0f, kCreepFirstMs, 1.0f, false, 0.5f);
    const auto strong = compute_creep_trigger(true, false, 0, 0.0f, kCreepFirstMs, 1.0f, false, 2.0f);
    CHECK(half == base / 2);
    CHECK(strong == kCreepAbsMaxTrigger);
}
