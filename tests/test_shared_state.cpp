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

TEST_CASE("a new player car starts from its own gear") {
    SharedState s;
    s.held = 4;
    s.pending = -1;
    s.new_player(0x2000);
    CHECK(s.player == 0x2000u);
    CHECK(s.held == -1);
    CHECK(s.pending == 0);
    CHECK(s.players_found == 1u);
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

    // Reverse gear, stopped: reverse lights stay lit via kReverseLightLt; LT never fights forward.
    CHECK(route_manual_triggers(0, 25000, true, 0.0f) == TriggerOut{25000, 0});
    CHECK(route_manual_triggers(0, 0, true, 0.0f) == TriggerOut{kReverseLightLt, 0});
    CHECK(route_manual_triggers(32767, 0, true, 0.0f) == TriggerOut{kReverseLightLt, 0});
    CHECK(route_manual_triggers(32767, 0, true, kStoppedSpeedMs) == TriggerOut{kReverseLightLt, 0});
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
}
