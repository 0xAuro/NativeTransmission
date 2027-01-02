#include <doctest/doctest.h>

#include <limits>
#include <vector>

#include "core/config.hpp"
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

TEST_CASE("DriveStateTable restores multiple cars independently and refuses invalid writes or overflow") {
    DriveStateTable<2> t;
    CHECK(t.empty());
    CHECK_FALSE(t.save(0, 1));       // null gearbox pointer ignored
    CHECK_FALSE(t.save(0x1000, 5));  // kDriveStateNone never saved over real state
    CHECK_FALSE(t.save(0x1000, -1));
    CHECK(t.empty());

    // Saving Car A and then Car B never overwrites or orphans Car A.
    CHECK(t.save(0x1000, 2));
    CHECK(t.save(0x2000, 3));
    CHECK(t.size() == 2);

    // Table full: third distinct gearbox is refused instead of evicting Car A or Car B.
    CHECK_FALSE(t.save(0x3000, 1));
    CHECK(t.size() == 2);

    // Re-saving an existing gearbox updates it in place.
    CHECK(t.save(0x1000, 4));
    CHECK(t.size() == 2);

    // Returning to Car A and Car B restores each car's own state exactly once.
    CHECK(t.take(0x1000) == 4);
    CHECK_FALSE(t.take(0x1000).has_value());
    CHECK(t.take(0x2000) == 3);
    CHECK(t.empty());
    CHECK_FALSE(t.take(0x3000).has_value());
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

TEST_CASE("exiting a vehicle applies configured Start Gear and clears stale reverse/shift/player state") {
    SharedState s;
    s.drive_mode = static_cast<std::uint8_t>(DriveMode::Manual);
    s.manual = true;
    s.live_start_gear = 2u;  // Park
    s.player = 0x1000;
    s.held = 0;
    s.in_reverse = true;
    s.clutch = true;
    s.stalled = true;
    s.pending = -2;
    const auto seq_before = s.player_reset_seq.load();
    s.on_exit_vehicle();
    CHECK(s.parked);
    CHECK(s.gear == -2);
    CHECK(s.player == 0u);
    CHECK(s.player_reset_seq.load() == seq_before + 1u);
    CHECK_FALSE(s.in_reverse);
    CHECK_FALSE(s.clutch);
    CHECK_FALSE(s.stalled);
    CHECK(s.held == -1);
    CHECK(s.pending == 0);

    // Start Gear = Neutral starts in Neutral (gear 0, unparked) on re-entry.
    s.live_start_gear = 1u;
    s.on_exit_vehicle();
    CHECK_FALSE(s.parked);
    CHECK(s.neutral_gear);
    CHECK(s.gear == 0);

    // Start Gear = First starts ready in 1st gear (unparked, not neutral).
    s.live_start_gear = 0u;
    s.on_exit_vehicle();
    CHECK_FALSE(s.parked);
    CHECK_FALSE(s.neutral_gear);
    CHECK(s.gear == 1);

    // Real Auto respects Start Gear too (Park / Neutral / Drive).
    s.manual = false;
    s.drive_mode = static_cast<std::uint8_t>(DriveMode::RealAuto);
    s.live_start_gear = 2u;
    s.on_exit_vehicle();
    CHECK(s.parked);
    CHECK(s.prnd_sel == static_cast<std::int8_t>(PrndPos::Park));
    s.live_start_gear = 1u;
    s.on_exit_vehicle();
    CHECK_FALSE(s.parked);
    CHECK(s.neutral_gear);
    CHECK(s.prnd_sel == static_cast<std::int8_t>(PrndPos::Neutral));

    // In Native Auto (Stock) mode, exiting clears Park and Neutral.
    s.drive_mode = static_cast<std::uint8_t>(DriveMode::Stock);
    s.in_reverse = true;
    s.on_exit_vehicle();
    CHECK_FALSE(s.parked);
    CHECK_FALSE(s.neutral_gear);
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

    // Forward gear, stopped: suppress LT normally, but pass both LT+RT during Two-Pedal standing burnout.
    CHECK(route_manual_triggers(32767, 0, false, 0.0f) == TriggerOut{0, 0});
    CHECK(route_manual_triggers(32767, 0, false, kStoppedSpeedMs) == TriggerOut{0, 0});
    CHECK(route_manual_triggers(0, 18000, false, 0.0f) == TriggerOut{0, 18000});
    CHECK(route_manual_triggers(24000, 26000, false, 0.0f, 0, false, false, std::nullopt, true) ==
          TriggerOut{24000, 26000});
    CHECK(route_manual_triggers(24000, 10000, false, 0.0f, 0, false, false, std::nullopt, true) ==
          TriggerOut{0, 10000});
    // Stopped with firm Brake + Gas passes both through for a clean native standing burnout (no brake flicker).
    CHECK(route_manual_triggers(24000, 26000, false, 0.0f, 0, false, false, std::nullopt, false) ==
          TriggerOut{24000, 26000});

    // Reverse gear, moving backward: RT drives reverse (sent as LT), LT brakes (sent as RT).
    // With creep_trigger = 0 (idle_creep disabled), no hidden LT creep floor is injected.
    CHECK(route_manual_triggers(0, 25000, true, 4.0f) == TriggerOut{25000, 0});
    CHECK(route_manual_triggers(0, 0, true, 4.0f) == TriggerOut{0, 0});
    CHECK(route_manual_triggers(20000, 0, true, 4.0f) == TriggerOut{0, 20000});
    // Sub-deadzone LT noise (<= kBrakeCancelRawLt) must never cancel reverse gas or leak into RT.
    CHECK(route_manual_triggers(1, 25000, true, 4.0f) == TriggerOut{25000, 0});
    CHECK(route_manual_triggers(kBrakeCancelRawLt, 25000, true, 4.0f) == TriggerOut{25000, 0});
    CHECK(route_manual_triggers(kBrakeCancelRawLt + 1, 25000, true, 4.0f) == TriggerOut{0, kBrakeCancelRawLt + 1});

    // Reverse gear, stopped: zero creep when idle_creep is off or clutch held; creeps only when creep_trigger > 0.
    CHECK(route_manual_triggers(0, 25000, true, 0.0f) == TriggerOut{25000, 0});
    CHECK(route_manual_triggers(0, 0, true, 0.0f) == TriggerOut{0, 0});
    CHECK(route_manual_triggers(0, 0, true, 0.0f, 3200) == TriggerOut{3200, 0});
    CHECK(route_manual_triggers(0, 0, true, 0.0f, 3200, false, true) == TriggerOut{0, 0});
    CHECK(route_manual_triggers(32767, 0, true, 0.0f) == TriggerOut{0, 0});
    CHECK(route_manual_triggers(32767, 0, true, kStoppedSpeedMs) == TriggerOut{0, 0});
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

TEST_CASE("car-aware engine damage respects per-car redline, top-gear cruising, throttle load, grace, and floor") {
    // Car-by-car threshold scales cleanly from low-revving trucks/diesels to high-revving supercars.
    CHECK(redline_wear_threshold_for(5000.0f, false) == doctest::Approx(0.970f));
    CHECK(redline_wear_threshold_for(7000.0f, false) == doctest::Approx(0.9775f));
    CHECK(redline_wear_threshold_for(9000.0f, false) == doctest::Approx(0.985f));
    CHECK(redline_wear_threshold_for(9000.0f, true) == doctest::Approx(0.995f));

    // Thermal multiplier stays 1.0x at normal/unknown temps and scales smoothly up to 1.5x when overheating.
    CHECK(redline_thermal_multiplier(std::numeric_limits<float>::quiet_NaN()) == doctest::Approx(1.0f));
    CHECK(redline_thermal_multiplier(95.0f) == doctest::Approx(1.0f));
    CHECK(redline_thermal_multiplier(117.5f) == doctest::Approx(1.25f));
    CHECK(redline_thermal_multiplier(140.0f) == doctest::Approx(1.5f));

    auto base_input = [] {
        RedlineWearInput in{};
        in.enabled = true;
        in.gear = 1;
        in.scale = 1.0f;
        in.top_rpm = 8500.0f;
        in.rpm = 8400.0f;  // 98.8% of 8500 (above supercar 98.5% threshold)
        in.throttle = 1.0f;
        in.coolant_temp_c = 90.0f;
        in.dt_sec = 1.0f;
        return in;
    };

    RedlineWearState state{};
    // Normal top-gear cruising at high RPM (cannot upshift further) never causes wear.
    {
        RedlineWearInput top_cruise = base_input();
        top_cruise.in_top_gear = true;
        for (int i = 0; i < 10; ++i) {
            const auto res = evaluate_redline_wear(top_cruise, state);
            CHECK(res.damage_hp == 0.0f);
            CHECK(res.cause == RedlineWearCause::None);
        }
        CHECK(state.timer_sec == 0.0f);
    }

    // Off-throttle coasting / engine braking near redline never causes wear.
    {
        RedlineWearInput coast = base_input();
        coast.throttle = 0.05f;
        for (int i = 0; i < 10; ++i) {
            CHECK(evaluate_redline_wear(coast, state).damage_hp == 0.0f);
        }
        CHECK(state.timer_sec == 0.0f);
    }

    // Spirited acceleration climbing steadily through redline all the way past nominal top_rpm
    // to the optimal shift point (even slowly in tall gears) never causes wear, and upshifting
    // always resets the redline abuse timer cleanly.
    {
        state.reset();
        RedlineWearInput climb = base_input();
        climb.top_rpm = 9500.0f;
        climb.dt_sec = 0.25f;
        // Slow tall-gear pull (+35 RPM every 0.25s = 140 RPM/s) all the way from 8500 to 9900 RPM.
        for (int i = 0; i < 40; ++i) {
            climb.rpm = 8500.0f + static_cast<float>(i) * 35.0f;
            CHECK(evaluate_redline_wear(climb, state).damage_hp == 0.0f);
        }
        CHECK(state.timer_sec == 0.0f);
    }

    // Dynamic peak-of-gear wall: a car capped at 8,600 RPM on a 9,500 RPM dial (90.5% share)
    // still takes wear when held pinned in 1st gear past 1.0s wall confirmation + 3.5s grace,
    // and resets immediately on upshift.
    {
        state.reset();
        RedlineWearInput cap = base_input();
        cap.top_rpm = 9500.0f;
        cap.rpm = 8600.0f;  // 90.5% share (>= 90% plateau floor, below nominal 98.5%)
        cap.dt_sec = 0.25f;
        // 1.0s wall confirmation (first 0.25s seeds peak + 4 ticks = 1.0s hold -> at_peak_plateau on 5th tick).
        for (int i = 0; i < 4; ++i) {
            CHECK(evaluate_redline_wear(cap, state).damage_hp == 0.0f);
        }
        // Hold pinned for the 3.5s grace window (14 ticks * 0.25s = 3.5s): still 0 wear inside grace.
        for (int i = 0; i < 14; ++i) {
            CHECK(evaluate_redline_wear(cap, state).damage_hp == 0.0f);
        }
        // Past grace: wear begins!
        const auto res = evaluate_redline_wear(cap, state);
        CHECK(res.cause == RedlineWearCause::SustainedRedline);
        CHECK(res.damage_hp > 0.0f);

        // Clean upshift to 2nd gear immediately resets timer_sec to 0.
        cap.gear = 2;
        cap.rpm = 7000.0f;
        cap.dt_sec = 0.1f;
        CHECK(evaluate_redline_wear(cap, state).damage_hp == 0.0f);
        CHECK(state.timer_sec == 0.0f);
    }

    // Electric vehicles never suffer redline wear; Soft limiter wears gently (0.55x) only past grace.
    {
        state.reset();
        RedlineWearInput ev = base_input();
        ev.is_electric = true;
        ev.limiter_cutting = true;
        ev.dt_sec = 6.0f;
        CHECK(evaluate_redline_wear(ev, state).damage_hp == 0.0f);

        state.reset();
        RedlineWearInput soft = base_input();
        soft.soft_limiter = true;
        soft.limiter_cutting = true;
        soft.dt_sec = kRedlineGraceSec;
        CHECK(evaluate_redline_wear(soft, state).damage_hp == 0.0f);
        soft.dt_sec = 1.0f;
        const auto soft_wear = evaluate_redline_wear(soft, state);
        CHECK(soft_wear.cause == RedlineWearCause::SustainedRedline);
        CHECK(soft_wear.damage_hp > 0.0f);
        CHECK(soft_wear.damage_hp < kRedlineBasePerSec);
    }

    // Sustained lower-gear limiter hold: respects grace, cools smoothly on lift-off, then applies scaled wear.
    {
        state.reset();
        RedlineWearInput pin = base_input();
        pin.limiter_cutting = true;
        CHECK(evaluate_redline_wear(pin, state).damage_hp == 0.0f);
        CHECK(state.timer_sec == doctest::Approx(1.0f));
        RedlineWearInput cool = pin;
        cool.limiter_cutting = false;
        cool.rpm = 5000.0f;
        cool.dt_sec = 0.2f;
        CHECK(evaluate_redline_wear(cool, state).damage_hp == 0.0f);
        CHECK(state.timer_sec == doctest::Approx(0.5f));
        cool.dt_sec = 0.5f;
        CHECK(evaluate_redline_wear(cool, state).damage_hp == 0.0f);
        CHECK(state.timer_sec == 0.0f);

        pin.dt_sec = kRedlineGraceSec;
        CHECK(evaluate_redline_wear(pin, state).damage_hp == 0.0f);
        pin.dt_sec = 1.0f;
        const auto wear1 = evaluate_redline_wear(pin, state);
        CHECK(wear1.cause == RedlineWearCause::SustainedRedline);
        CHECK(wear1.damage_hp >= kRedlineBasePerSec);
        pin.scale = 2.0f;
        const auto wear2 = evaluate_redline_wear(pin, state);
        CHECK(wear2.damage_hp > wear1.damage_hp * 1.8f);
    }

    // Unloaded rev-bombing (Neutral/Park/Clutch/Handbrake) uses 2.5s grace and applies UnloadedRev wear
    // even when Hard limiter bounces RPM slightly below top_rpm while limiter_cutting is active.
    {
        state.reset();
        RedlineWearInput rev_bomb = base_input();
        rev_bomb.unloaded = true;
        rev_bomb.hard_limiter = true;
        rev_bomb.limiter_cutting = true;
        rev_bomb.rpm = 8500.0f * 0.90f;
        rev_bomb.dt_sec = kUnloadedRedlineGraceSec;
        CHECK(evaluate_redline_wear(rev_bomb, state).damage_hp == 0.0f);
        rev_bomb.dt_sec = 1.0f;
        const auto res = evaluate_redline_wear(rev_bomb, state);
        CHECK(res.cause == RedlineWearCause::UnloadedRev);
        CHECK(res.damage_hp >= kRedlineBasePerSec * 1.15f);
    }

    // True mechanical over-rev (> 122% top_rpm) deals faster wear even in top gear or with soft limiter.
    {
        state.reset();
        RedlineWearInput overrev = base_input();
        overrev.in_top_gear = true;
        overrev.soft_limiter = true;
        overrev.throttle = 0.0f;
        overrev.rpm = 8500.0f * 1.25f;
        overrev.dt_sec = kOverRevGraceSec;
        CHECK(evaluate_redline_wear(overrev, state).damage_hp == 0.0f);
        overrev.dt_sec = 1.0f;
        const auto res = evaluate_redline_wear(overrev, state);
        CHECK(res.cause == RedlineWearCause::MechanicalOverRev);
        CHECK(res.damage_hp > kRedlineBasePerSec * 1.5f);
    }

    // Disabled toggle causes 0 damage and resets timer.
    {
        RedlineWearInput off = base_input();
        off.enabled = false;
        off.dt_sec = 2.0f;
        CHECK(evaluate_redline_wear(off, state).damage_hp == 0.0f);
        CHECK(state.timer_sec == 0.0f);
    }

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

TEST_CASE("Park cannot be engaged while in motion, engages when stopped, and shifts cleanly out into 1st or R") {
    // Moving faster than kStoppedSpeedMs: Park request is refused and pending shifts stay intact.
    CHECK(step_park_state(false, 2, 0, true, 5.0f, 1, 0) == ParkStep{false, 2, 0});
    CHECK(step_park_state(false, 1, -1, true, kStoppedSpeedMs + 0.05f, 1, 0) == ParkStep{false, 1, -1});

    // Stopped (<= kStoppedSpeedMs): Park engages and clears pending shifts.
    CHECK(step_park_state(false, 1, -1, true, 0.0f, 1, 0) == ParkStep{true, 1, 0});
    CHECK(step_park_state(false, 2, 0, true, kStoppedSpeedMs, 1, 0) == ParkStep{true, 2, 0});

    // Already parked with no shift: stays parked.
    CHECK(step_park_state(true, 1, 0, false, 0.0f, 1, 0) == ParkStep{true, 1, 0});

    // Shifting up out of Park enters 1st gear.
    CHECK(step_park_state(true, 3, +1, false, 0.0f, 1, 0) == ParkStep{false, 1, 0});

    // Shifting down out of Park enters Reverse when available, or 1st if the gearbox has no reverse.
    CHECK(step_park_state(true, 1, -1, false, 0.0f, 1, 0) == ParkStep{false, 0, 0});
    CHECK(step_park_state(true, 1, -1, false, 0.0f, 1, -1) == ParkStep{false, 1, 0});
}

TEST_CASE("Manual mode Neutral sits cleanly between Reverse and 1st with moving reverse lockout") {
    // 1st -> Neutral on shift down (works both stopped and while coasting forward).
    CHECK(step_manual_neutral(false, false, 1, 1, -1, 1, 0, true, 0.0f) == ManualNeutralStep{true, 1, 0});
    CHECK(step_manual_neutral(false, false, 1, 1, -1, 1, 0, true, 8.0f) == ManualNeutralStep{true, 1, 0});

    // Neutral -> 1st on shift up.
    CHECK(step_manual_neutral(false, true, 1, 1, +1, 1, 0, true, 0.0f) == ManualNeutralStep{false, 1, 0});

    // Neutral -> Reverse on shift down when stopped or rolling back; blocked while moving forward with lockout on.
    CHECK(step_manual_neutral(false, true, 1, 1, -1, 1, 0, true, 0.0f) == ManualNeutralStep{false, 0, 0});
    CHECK(step_manual_neutral(false, true, 1, 1, -1, 1, 0, true, -2.0f) == ManualNeutralStep{false, 0, 0});
    CHECK(step_manual_neutral(false, true, 1, 1, -1, 1, 0, true, 5.0f) == ManualNeutralStep{true, 1, 0});
    CHECK(step_manual_neutral(false, true, 1, 1, -1, 1, 0, false, 5.0f) == ManualNeutralStep{false, 0, 0});

    // Reverse -> Neutral on shift up (single tap stops in N; double tap advances straight to 1st).
    CHECK(step_manual_neutral(false, false, 0, 0, +1, 1, 0, true, 0.0f) == ManualNeutralStep{true, 1, 0});
    CHECK(step_manual_neutral(false, false, 0, 0, +2, 1, 0, true, 0.0f) == ManualNeutralStep{false, 1, 0});

    // 2nd -> 1st stays a normal downshift (does not skip into Neutral).
    CHECK(step_manual_neutral(false, false, 2, 2, -1, 1, 0, true, 10.0f) == ManualNeutralStep{false, 2, -1});

    // Bikes / gearboxes without reverse: 1st <-> N works, shift down from N stays in N.
    CHECK(step_manual_neutral(false, false, 1, 1, -1, 1, -1, true, 0.0f) == ManualNeutralStep{true, 1, 0});
    CHECK(step_manual_neutral(false, true, 1, 1, -1, 1, -1, true, 0.0f) == ManualNeutralStep{true, 1, 0});

    // Parked always clears neutral.
    CHECK(step_manual_neutral(true, true, 1, 1, 0, 1, 0, true, 0.0f) == ManualNeutralStep{false, 1, 0});
}

TEST_CASE("StartGear::Sport starts Real Auto in Sport (S) when enabled and falls back cleanly to 1st/Drive otherwise") {
    SharedState s;
    const auto sg_sport = static_cast<std::uint8_t>(StartGear::Sport);
    s.live_start_gear.store(sg_sport, std::memory_order_relaxed);

    // 1. Real Auto + Sport mode enabled -> starts in Sport (S).
    s.live_auto_sport_mode.store(true, std::memory_order_relaxed);
    s.apply_start_gear(DriveMode::RealAuto, sg_sport, true);
    CHECK(s.prnd_sel.load(std::memory_order_relaxed) == static_cast<std::int8_t>(PrndPos::Sport));
    CHECK(s.sport_active.load(std::memory_order_relaxed));
    CHECK_FALSE(s.parked.load(std::memory_order_relaxed));
    CHECK_FALSE(s.neutral_gear.load(std::memory_order_relaxed));
    CHECK(s.gear.load(std::memory_order_relaxed) == 1);

    // 2. Real Auto + Sport mode disabled -> falls back cleanly to Drive (D) / 1st.
    s.live_auto_sport_mode.store(false, std::memory_order_relaxed);
    s.apply_start_gear(DriveMode::RealAuto, sg_sport, true);
    CHECK(s.prnd_sel.load(std::memory_order_relaxed) == static_cast<std::int8_t>(PrndPos::Drive));
    CHECK_FALSE(s.sport_active.load(std::memory_order_relaxed));
    CHECK_FALSE(s.parked.load(std::memory_order_relaxed));
    CHECK_FALSE(s.neutral_gear.load(std::memory_order_relaxed));
    CHECK(s.gear.load(std::memory_order_relaxed) == 1);

    // 3. Manual mode (even when auto_sport_mode is true) -> falls back cleanly to 1st gear.
    s.live_auto_sport_mode.store(true, std::memory_order_relaxed);
    s.apply_start_gear(DriveMode::Manual, sg_sport, true);
    CHECK_FALSE(s.sport_active.load(std::memory_order_relaxed));
    CHECK_FALSE(s.parked.load(std::memory_order_relaxed));
    CHECK_FALSE(s.neutral_gear.load(std::memory_order_relaxed));
    CHECK(s.gear.load(std::memory_order_relaxed) == 1);

    // 4. Cycling into Real Auto via toggle() honors Sport (S) when enabled and falls back when disabled.
    s.live_real_auto_mode.store(true, std::memory_order_relaxed);
    s.drive_mode.store(static_cast<std::uint8_t>(DriveMode::Stock), std::memory_order_relaxed);
    s.in_vehicle.store(static_cast<std::uint8_t>(InVehicle::Yes), std::memory_order_relaxed);
    s.engine_running.store(true, std::memory_order_relaxed);
    s.veh_engine_was_on.store(true, std::memory_order_relaxed);
    s.toggle();
    CHECK(s.current_drive_mode() == DriveMode::RealAuto);
    CHECK(s.prnd_sel.load(std::memory_order_relaxed) == static_cast<std::int8_t>(PrndPos::Sport));
    CHECK(s.sport_active.load(std::memory_order_relaxed));

    s.live_auto_sport_mode.store(false, std::memory_order_relaxed);
    s.drive_mode.store(static_cast<std::uint8_t>(DriveMode::Stock), std::memory_order_relaxed);
    s.toggle();
    CHECK(s.current_drive_mode() == DriveMode::RealAuto);
    CHECK(s.prnd_sel.load(std::memory_order_relaxed) == static_cast<std::int8_t>(PrndPos::Drive));
    CHECK_FALSE(s.sport_active.load(std::memory_order_relaxed));
}

TEST_CASE("moving forward 1st -> Reverse triggers reverse-slam damage detection, stopped or parked does not") {
    // Moving forward > kReverseShiftDamageSpeedMs and downshifting from 1st (1) to Reverse (0): slam!
    CHECK(is_moving_reverse_slam(false, -1, 1, 0, 1, 0, 6.0f));
    CHECK(is_moving_reverse_slam(false, -1, 2, 0, 1, 0, kReverseShiftDamageSpeedMs + 0.1f));

    // Stopped or crawling (<= kReverseShiftDamageSpeedMs): safe, no slam.
    CHECK_FALSE(is_moving_reverse_slam(false, -1, 1, 0, 1, 0, 0.0f));
    CHECK_FALSE(is_moving_reverse_slam(false, -1, 1, 0, 1, 0, kReverseShiftDamageSpeedMs));

    // Shifting out of Park into Reverse, or upshifting, or staying in Reverse, or downshifting 2->1: not a slam.
    CHECK_FALSE(is_moving_reverse_slam(true, -1, 1, 0, 1, 0, 10.0f));
    CHECK_FALSE(is_moving_reverse_slam(false, +1, 1, 0, 1, 0, 10.0f));
    CHECK_FALSE(is_moving_reverse_slam(false, -1, 0, 0, 1, 0, 10.0f));
    CHECK_FALSE(is_moving_reverse_slam(false, -1, 2, 1, 1, 0, 10.0f));

    // Neutral -> Reverse while rolling forward with reverse_lockout_moving = false:
    // step_manual_neutral consumes pending into held=0 (Reverse) with pending=0; preserving raw_pending=-1
    // still detects the moving reverse slam!
    const ManualNeutralStep to_n = step_manual_neutral(false, false, 1, 1, -1, 1, 0, false, 10.0f);
    CHECK(to_n.neutral);
    const ManualNeutralStep n_to_r = step_manual_neutral(false, true, 1, 1, -1, 1, 0, false, 10.0f);
    CHECK_FALSE(n_to_r.neutral);
    CHECK(n_to_r.held == 0);
    CHECK(n_to_r.pending == 0);
    CHECK(is_moving_reverse_slam(false, -1, 1, n_to_r.held, 1, 0, 10.0f));
}

TEST_CASE("effective throttle zeroes during clutch slope-roll coast, brake-only, shift cut, and idle reverse") {
    // Clutch held with physical RT released (rolling down a slope in neutral): suppress coast-nudge revving.
    CHECK(compute_effective_throttle(0.05f, 0.0f, false, false, true, false, false) == 0.0f);
    // Clutch held with physical RT pressed (rev-matching / free-revving): allow full throttle!
    CHECK(compute_effective_throttle(0.8f, 0.8f, false, false, true, false, false) == doctest::Approx(0.8f));
    // Normal forward driving: throttle passes through.
    CHECK(compute_effective_throttle(0.6f, 0.6f, false, false, false, false, false) == doctest::Approx(0.6f));
    // Brake-only or upshift throttle cut: suppressed.
    CHECK(compute_effective_throttle(0.4f, 0.0f, true, false, false, false, false) == 0.0f);
    CHECK(compute_effective_throttle(0.9f, 0.9f, false, true, false, false, false) == 0.0f);
    // Reverse idle (not creeping): suppressed; reverse creeping or gas pressed: passes through.
    CHECK(compute_effective_throttle(0.1f, 0.0f, false, false, false, true, false) == 0.0f);
    CHECK(compute_effective_throttle(0.1f, 0.0f, false, false, false, true, true) == doctest::Approx(0.1f));
    CHECK(compute_effective_throttle(0.7f, 0.7f, false, false, false, true, false) == doctest::Approx(0.7f));
}

TEST_CASE("manual stall triggers when lugging at rest in 2nd+ without clutch and restarts cleanly") {
    // Lugging to a stop in 2nd gear without clutch accumulates toward kStallHoldSec, then stalls.
    StallStep st = step_stall_state(false, 0.0f, true, true, false, false, 2, 0.0f, 0.0f, kStallHoldSec * 0.5f);
    CHECK_FALSE(st.stalled);
    CHECK(st.cmd == EngineCmd::None);
    CHECK(st.stall_sec == doctest::Approx(kStallHoldSec * 0.5f));

    st = step_stall_state(st.stalled, st.stall_sec, true, true, false, false, 2, 0.0f, 0.0f, kStallHoldSec * 0.6f);
    CHECK(st.stalled);
    CHECK(st.cmd == EngineCmd::KeepOff);

    // Holding clutch or being in 1st gear or Park never stalls.
    CHECK_FALSE(step_stall_state(false, 0.0f, true, true, false, true, 2, 0.0f, 0.0f, 2.0f).stalled);
    CHECK_FALSE(step_stall_state(false, 0.0f, true, true, false, false, 1, 0.0f, 0.0f, 2.0f).stalled);
    CHECK_FALSE(step_stall_state(false, 0.0f, true, true, true, false, 2, 0.0f, 0.0f, 2.0f).stalled);

    // While stalled in 2nd without clutch, pressing RT does NOT restart (keeps engine off).
    st = step_stall_state(true, 0.0f, false, true, false, false, 2, 0.0f, 0.5f, 0.016f);
    CHECK(st.stalled);
    CHECK(st.cmd == EngineCmd::KeepOff);

    // Pressing RT (> 0.15) with clutch, or in 1st gear, or in Park restarts the engine.
    CHECK(step_stall_state(true, 0.0f, false, true, false, true, 2, 0.0f, 0.3f, 0.016f) ==
          StallStep{false, 0.0f, EngineCmd::Restart});
    CHECK(step_stall_state(true, 0.0f, false, true, false, false, 1, 0.0f, 0.3f, 0.016f) ==
          StallStep{false, 0.0f, EngineCmd::Restart});
    CHECK(step_stall_state(true, 0.0f, false, true, true, false, -2, 0.0f, 0.3f, 0.016f) ==
          StallStep{false, 0.0f, EngineCmd::Restart});
}

TEST_CASE("probe_fresh vs hud_probe_fresh hides HUD promptly on pause") {
    SharedState s;
    s.probe_seen_ms = 1000;
    CHECK(s.probe_fresh(1199));
    CHECK_FALSE(s.probe_fresh(1200));
    CHECK(s.hud_probe_fresh(1149));
    CHECK_FALSE(s.hud_probe_fresh(1150));
}

TEST_CASE("step_pre_drive_shift leaves Park into 1st or Reverse without revving first") {
    SharedState s;
    s.manual = true;
    s.parked = true;
    s.gear = -2;

    // Shift up from Park -> 1st gear immediately, with 1st-gear idle creep active.
    s.pending = 1;
    s.step_pre_drive_shift(0.0f);
    CHECK_FALSE(s.parked);
    CHECK_FALSE(s.in_reverse);
    CHECK(s.gear == 1);
    CHECK(s.pending == 0);
    CHECK(s.creep_target_ms.load() == doctest::Approx(kCreepFirstMs));
    CHECK(s.creep_torque_scale.load() == doctest::Approx(1.0f));

    // Shift down from 1st -> Reverse, then back up -> 1st.
    s.pending = -1;
    s.step_pre_drive_shift(0.0f);
    CHECK_FALSE(s.parked);
    CHECK(s.in_reverse);
    CHECK(s.gear == -1);
    CHECK(s.creep_target_ms.load() == doctest::Approx(kCreepReverseMs));

    // new_player preserves Reverse in manual mode so gearbox lock-on keeps Reverse.
    s.new_player(0x4000);
    CHECK(s.in_reverse);

    // Re-engaging Park while stopped returns to Park and clears creep.
    s.park_req = true;
    s.step_pre_drive_shift(0.0f);
    CHECK(s.parked);
    CHECK_FALSE(s.in_reverse);
    CHECK(s.gear == -2);
    CHECK(s.creep_target_ms.load() == 0.0f);

    // Shift down from Park -> Reverse directly.
    s.pending = -1;
    s.step_pre_drive_shift(0.0f);
    CHECK_FALSE(s.parked);
    CHECK(s.in_reverse);
    CHECK(s.gear == -1);
}

TEST_CASE("gamepad and keyboard clutch states combine independently without stomping each other") {
    SharedState s;
    CHECK_FALSE(s.clutch.load());

    // Keyboard clutch held while gamepad polls false (default input = auto scenario).
    s.set_kb_clutch(true);
    CHECK(s.clutch.load());
    s.set_pad_clutch(false);
    CHECK(s.clutch.load());

    // Gamepad clutch also pressed, then keyboard released: clutch remains engaged via gamepad.
    s.set_pad_clutch(true);
    s.set_kb_clutch(false);
    CHECK(s.clutch.load());

    // Gamepad released: clutch disengages cleanly.
    s.set_pad_clutch(false);
    CHECK_FALSE(s.clutch.load());

    // Toggle and vehicle exit clear both clutch sources.
    s.set_kb_clutch(true);
    s.set_pad_clutch(true);
    s.toggle();
    CHECK_FALSE(s.clutch.load());
    CHECK_FALSE(s.kb_clutch.load());
    CHECK_FALSE(s.pad_clutch.load());
}

TEST_CASE("is_paused detects stale script probe only after natives have gone live") {
    SharedState s;
    // Fallback mode (natives not live yet): never considered paused.
    CHECK_FALSE(s.is_paused(5000));

    s.probe_seen_ms = 1000;
    CHECK_FALSE(s.is_paused(1150));
    CHECK(s.is_paused(1200));
    CHECK(s.is_paused(2000));
}

TEST_CASE("DriveStateTable::drain visits all saved entries once and empties the table") {
    DriveStateTable<4> t;
    CHECK(t.save(0x1000, 1));
    CHECK(t.save(0x2000, 4));
    int count = 0;
    std::int32_t sum = 0;
    t.drain([&](std::uintptr_t key, std::int32_t state) {
        CHECK((key == 0x1000u || key == 0x2000u));
        ++count;
        sum += state;
    });
    CHECK(count == 2);
    CHECK(sum == 5);
    CHECK(t.empty());
}

TEST_CASE("step_pre_drive_shift allows downshifting and parking out of a 3rd-gear stall and normalizes neutral") {
    SharedState s;
    s.manual = true;
    s.gear = 0;
    // Spawning in a running car with start_manual = true normalizes displayed gear 0 -> 1.
    s.step_pre_drive_shift(0.0f);
    CHECK(s.gear == 1);
    CHECK(s.creep_target_ms.load() == doctest::Approx(kCreepFirstMs));

    // Simulate stalling in 3rd gear (gear = 3, held = 3, engine stopped).
    s.gear = 3;
    s.held = 3;
    s.stalled = true;
    s.engine_running = false;
    s.step_pre_drive_shift(0.0f);
    CHECK(s.creep_target_ms.load() == 0.0f);

    // Downshift twice while stalled: 3 -> 2 -> 1 so engine can restart on RT without a clutch button.
    s.pending = -1;
    s.step_pre_drive_shift(0.0f);
    CHECK(s.gear == 2);
    CHECK(s.held == 2);

    s.pending = -1;
    s.step_pre_drive_shift(0.0f);
    CHECK(s.gear == 1);
    CHECK(s.held == 1);

    // Holding shift-down while stalled in 3rd engages Park (P) directly.
    s.gear = 3;
    s.held = 3;
    s.park_req = true;
    s.step_pre_drive_shift(0.0f);
    CHECK(s.parked);
    CHECK(s.gear == -2);
    CHECK(s.held == -1);
}

TEST_CASE("should_hold_auto_brake_lights illuminates when stopped in automatic mode with hysteresis") {
    // Engages when fully stopped in automatic mode with engine running (both after forward and reverse stops).
    CHECK(should_hold_auto_brake_lights(true, true, false, true, false, 0.0f, 0.0f, 0.0f, 0.0f));
    CHECK(should_hold_auto_brake_lights(true, true, false, true, false, kAutoBrakeLightEnterSpeedMs, 0.0f, 0.0f, 0.0f));

    // Does not engage while still rolling above enter threshold.
    CHECK_FALSE(should_hold_auto_brake_lights(true, true, false, true, false, kAutoBrakeLightEnterSpeedMs + 0.05f, 0.0f,
                                              0.0f, 0.0f));

    // Once active, hysteresis holds until rolling past exit threshold.
    CHECK(should_hold_auto_brake_lights(true, true, false, true, true, 0.25f, 0.0f, 0.0f, 0.0f));
    CHECK(should_hold_auto_brake_lights(true, true, false, true, true, kAutoBrakeLightExitSpeedMs, 0.0f, 0.0f, 0.0f));
    CHECK_FALSE(should_hold_auto_brake_lights(true, true, false, true, true, kAutoBrakeLightExitSpeedMs + 0.05f, 0.0f,
                                              0.0f, 0.0f));

    // Releases immediately when pressing gas (RT), brake/reverse (LT), or gearbox throttle.
    CHECK_FALSE(should_hold_auto_brake_lights(true, true, false, true, true, 0.0f, 0.1f, 0.0f, 0.0f));
    CHECK_FALSE(should_hold_auto_brake_lights(true, true, false, true, true, 0.0f, 0.0f, 0.1f, 0.0f));
    CHECK_FALSE(should_hold_auto_brake_lights(true, true, false, true, true, 0.0f, 0.0f, 0.0f, 0.1f));

    // Releases when disabled, out of vehicle, in manual mode, or engine off.
    CHECK_FALSE(should_hold_auto_brake_lights(false, true, false, true, true, 0.0f, 0.0f, 0.0f, 0.0f));
    CHECK_FALSE(should_hold_auto_brake_lights(true, false, false, true, true, 0.0f, 0.0f, 0.0f, 0.0f));
    CHECK_FALSE(should_hold_auto_brake_lights(true, true, true, true, true, 0.0f, 0.0f, 0.0f, 0.0f));
    CHECK_FALSE(should_hold_auto_brake_lights(true, true, false, false, true, 0.0f, 0.0f, 0.0f, 0.0f));
}

TEST_CASE("should_hold_reverse_lights keeps backup lamps lit in Manual and Real Auto reverse") {
    // Active whenever in Reverse in a controlled mode with engine running.
    CHECK(should_hold_reverse_lights(true, true, true, true, true, false, false));

    // Never interferes with Native Auto (controlled_mode == false).
    CHECK_FALSE(should_hold_reverse_lights(false, true, true, true, true, false, false));

    // Releases when out of vehicle, not driver, engine off, not in reverse, parked, or in neutral.
    CHECK_FALSE(should_hold_reverse_lights(true, false, true, true, true, false, false));
    CHECK_FALSE(should_hold_reverse_lights(true, true, false, true, true, false, false));
    CHECK_FALSE(should_hold_reverse_lights(true, true, true, false, true, false, false));
    CHECK_FALSE(should_hold_reverse_lights(true, true, true, true, false, false, false));
    CHECK_FALSE(should_hold_reverse_lights(true, true, true, true, true, true, false));
    CHECK_FALSE(should_hold_reverse_lights(true, true, true, true, true, false, true));
}

TEST_CASE("resolve_display_gear avoids Neutral and stale Park in automatic mode and before lock-on") {
    // Automatic mode maps Neutral (0) and stale Park (-2) to 1st even when driving is true.
    CHECK(resolve_display_gear(false, false, false, false, 0) == 1);
    CHECK(resolve_display_gear(false, true, false, false, 0) == 1);
    CHECK(resolve_display_gear(false, true, false, false, -2) == 1);
    CHECK(resolve_display_gear(false, true, false, false, -1) == -1);
    CHECK(resolve_display_gear(false, true, false, false, 3) == 3);

    // Manual mode shows Park when parked, 1st/Reverse instead of Neutral before lock-on,
    // and preserves live gears once driving.
    CHECK(resolve_display_gear(true, false, true, false, 0) == -2);
    CHECK(resolve_display_gear(true, true, true, false, 1) == -2);
    CHECK(resolve_display_gear(true, false, false, false, 0) == 1);
    CHECK(resolve_display_gear(true, false, false, true, 0) == -1);
    CHECK(resolve_display_gear(true, true, false, false, 0) == 0);
    CHECK(resolve_display_gear(true, true, false, false, 4) == 4);
}

TEST_CASE("route_manual_triggers uses signed forward velocity so LT always brakes regardless of direction") {
    // Forward gear (D / 1st) while moving backward (e.g. rolling back on a hill or switching
    // from Native Auto reverse): LT must NEVER pass through to game LT (which would reverse-accelerate).
    CHECK(route_manual_triggers(22000, 0, false, 4.0f, 0, false, false, -4.0f) == TriggerOut{0, 22000});
    CHECK(route_manual_triggers(22000, 10000, false, 4.0f, 0, false, false, -4.0f) == TriggerOut{0, 22000});
    CHECK(route_manual_triggers(10000, 25000, false, 4.0f, 0, false, false, -4.0f) == TriggerOut{0, 25000});
    // Sub-deadzone LT noise while rolling backward in a forward gear never leaks to game LT.
    CHECK(route_manual_triggers(kBrakeCancelRawLt, 0, false, 4.0f, 0, false, false, -4.0f) == TriggerOut{0, 0});
    // Reverse gear while moving forward (e.g. rolling forward downhill in R): LT brakes on game LT, never RT.
    CHECK(route_manual_triggers(22000, 0, true, 4.0f, 0, false, false, 4.0f) == TriggerOut{22000, 0});
    CHECK(route_manual_triggers(0, 18000, true, 4.0f, 0, false, false, 4.0f) == TriggerOut{18000, 0});
    // Reverse gear while moving backward: LT brakes on game RT as expected.
    CHECK(route_manual_triggers(22000, 0, true, 4.0f, 0, false, false, -4.0f) == TriggerOut{0, 22000});
    // Stopped (signed velocity within [-kStoppedSpeedMs, +kStoppedSpeedMs]) even if lateral speed is non-zero.
    CHECK(route_manual_triggers(32767, 0, false, 2.0f, 0, false, false, -0.2f) == TriggerOut{0, 0});
    CHECK(route_manual_triggers(32767, 0, true, 2.0f, 0, false, false, 0.2f) == TriggerOut{0, 0});
}

TEST_CASE("toggling from Native Auto to Real Auto while reversing stays in Reverse and turns LT into brakes") {
    SharedState s;
    s.live_real_auto_mode = true;
    s.in_vehicle = static_cast<std::int8_t>(InVehicle::Yes);
    s.drive_mode = static_cast<std::uint8_t>(DriveMode::Stock);
    s.road_speed.store(5.0f);
    s.forward_speed.store(-5.0f);
    s.forward_speed_valid = true;

    s.toggle();  // Stock -> RealAuto while actively reversing
    CHECK(s.current_drive_mode() == DriveMode::RealAuto);
    CHECK(s.prnd_sel == static_cast<std::int8_t>(PrndPos::Reverse));
    CHECK(s.in_reverse);
    CHECK_FALSE(s.parked);
    CHECK(s.gear == -1);

    // Holding LT now routes to RT (backward brake), never LT (reverse throttle).
    CHECK(route_manual_triggers(28000, 0, s.in_reverse, s.road_speed.load(), 0, s.parked, false,
                                s.signed_forward_speed()) == TriggerOut{0, 28000});

    // Toggling RealAuto -> Manual while in Reverse preserves Reverse instead of dropping it for a frame.
    s.toggle();
    CHECK(s.current_drive_mode() == DriveMode::Manual);
    CHECK(s.in_reverse);
    CHECK(s.gear == -1);
}

TEST_CASE("route_manual_triggers passes LT through when vehicle has no reverse gear") {
    // Motorcycles without a reverse gear let LT brake and foot-reverse at a stop,
    // while Park still suppresses LT so the bike stays parked.
    CHECK(route_manual_triggers(24000, 0, false, 0.0f, 0, false, false, 0.0f, false, false) == TriggerOut{24000, 0});
    CHECK(route_manual_triggers(24000, 0, false, 1.0f, 0, false, false, -1.0f, false, false) == TriggerOut{24000, 0});
    CHECK(route_manual_triggers(24000, 8000, false, 0.0f, 0, true, false, 0.0f, false, false) == TriggerOut{0, 8000});

    // Motorcycles report uses_reverse_gear() == false even if the gearbox struct has a reverse slot,
    // and pre-drive downshifts stop cleanly at 1st gear / Neutral instead of entering Reverse.
    SharedState s;
    s.has_reverse_gear = true;
    s.is_motorcycle = true;
    CHECK_FALSE(s.uses_reverse_gear());
    s.manual = true;
    s.drive_mode = static_cast<std::uint8_t>(DriveMode::Manual);
    s.gear = 1;
    s.pending = -2;
    s.step_pre_drive_shift(0.0f);
    CHECK_FALSE(s.in_reverse);
    CHECK(s.gear == 1);

    s.manual = false;
    s.drive_mode = static_cast<std::uint8_t>(DriveMode::RealAuto);
    s.prnd_sel = static_cast<std::int8_t>(PrndPos::Drive);
    s.pending = -3;
    s.step_pre_drive_shift(0.0f);
    CHECK_FALSE(s.in_reverse);
    CHECK(s.prnd_sel == static_cast<std::int8_t>(PrndPos::Neutral));
    CHECK(s.neutral_gear);
}

TEST_CASE("route_manual_triggers passes both pedals through for rolling native two-pedal burnouts") {
    // At 3.0 m/s (above kStoppedSpeedMs, below burnout 6.5 m/s ceiling) with Brake+Gas held:
    // both LT and full RT pass through cleanly (bypassing soft-throttle caps during burnout).
    CHECK(route_manual_triggers(26000, 28000, false, 3.0f, 0, false, false, 3.0f, true, true, 0.45f) ==
          TriggerOut{26000, 28000});
    // Below gas threshold (raw_rt < 19000), normal braking applies throttle_cap.
    CHECK(route_manual_triggers(26000, 12000, false, 3.0f, 0, false, false, 3.0f, true, true, 1.0f) ==
          TriggerOut{26000, 12000});
}

TEST_CASE("DriveStateTable saves and restores progressive clutch entries atomically") {
    DriveStateTable<4> t;
    CHECK(t.save_with_clutch(0x1000, 2, 0.85f, 0.90f));
    CHECK(t.save(0x2000, 1));
    const auto e1 = t.take_entry(0x1000);
    REQUIRE(e1.has_value());
    CHECK(e1->drive_state == 2);
    CHECK(e1->has_clutch);
    CHECK(e1->clutch_now == doctest::Approx(0.85f));
    CHECK(e1->clutch_target == doctest::Approx(0.90f));

    std::size_t drained = 0;
    t.drain_entries([&](std::uintptr_t key, const SavedDriveEntry& entry) {
        CHECK(key == 0x2000u);
        CHECK(entry.drive_state == 1);
        CHECK_FALSE(entry.has_clutch);
        ++drained;
    });
    CHECK(drained == 1u);
    CHECK(t.empty());
}

TEST_CASE("driver_gas and driver_brake unify keyboard W/S with gamepad RT/LT and respect soft throttle") {
    SharedState s;
    CHECK(s.driver_gas() == 0.0f);
    CHECK(s.driver_brake() == 0.0f);
    CHECK(s.effective_driver_gas() == 0.0f);

    // Keyboard W held with gamepad idle: full driver_gas intent (1.0), soft cap reflected in effective_driver_gas.
    s.kb_gas.store(1.0f);
    CHECK(s.driver_gas() == doctest::Approx(1.0f));
    CHECK(s.effective_driver_gas() == doctest::Approx(1.0f));
    s.kb_soft_active.store(true);
    s.kb_throttle_cap.store(0.45f);
    CHECK(s.driver_gas() == doctest::Approx(1.0f));
    CHECK(s.effective_driver_gas() == doctest::Approx(0.45f));

    // Gamepad RT higher than soft cap overrides effective_driver_gas cleanly.
    s.rt.store(0.80f);
    CHECK(s.effective_driver_gas() == doctest::Approx(0.80f));

    // Keyboard S cancels pre-drive idle creep even when gamepad LT is 0.
    s.manual.store(true);
    s.drive_mode.store(static_cast<std::uint8_t>(DriveMode::Manual));
    s.gear.store(1);
    s.engine_running.store(true);
    s.kb_brake.store(1.0f);
    s.step_pre_drive_shift(0.0f);
    CHECK(s.driver_brake() == doctest::Approx(1.0f));
    CHECK(s.creep_target_ms.load() == 0.0f);

    // Exiting vehicle clears keyboard pedals and soft throttle state.
    s.on_exit_vehicle();
    CHECK(s.kb_gas.load() == 0.0f);
    CHECK(s.kb_brake.load() == 0.0f);
    CHECK_FALSE(s.kb_soft_active.load());
    CHECK(s.kb_throttle_cap.load() == doctest::Approx(1.0f));
}

TEST_CASE("should_hold_auto_gear never traps gear while holding W/RT or braking and only holds on coast") {
    // Holding keyboard W (driver_gas=1.0) or engine throttle (0.45 soft) must NEVER lock 1st gear!
    CHECK_FALSE(should_hold_auto_gear(true, 1.0f, 1.0f, 0.0f, 8.0f, 1, 1, 6));
    CHECK_FALSE(should_hold_auto_gear(true, 1.0f, 0.45f, 0.0f, 8.0f, 1, 1, 6));
    CHECK_FALSE(should_hold_auto_gear(true, 0.0f, 0.45f, 0.0f, 8.0f, 1, 1, 6));
    // Braking must NOT hold gear so deceleration downshifts cleanly.
    CHECK_FALSE(should_hold_auto_gear(true, 0.0f, 0.0f, 0.5f, 15.0f, 5, 1, 6));
    // Low speed (<= 4.0 m/s) or disabled does not hold gear.
    CHECK_FALSE(should_hold_auto_gear(true, 0.0f, 0.0f, 0.0f, 4.0f, 2, 1, 6));
    CHECK_FALSE(should_hold_auto_gear(false, 0.0f, 0.0f, 0.0f, 15.0f, 2, 1, 6));
    // Genuine off-throttle, off-brake coasting above 4 m/s in a valid forward gear holds gear.
    CHECK(should_hold_auto_gear(true, 0.0f, 0.0f, 0.0f, 12.0f, 3, 1, 6));
}

TEST_CASE("should_auto_fast_shift avoids premature mid-RPM upshifts and deceleration hunting") {
    // High-RPM upshift (>= 95% redline) fires when hold_gear is false.
    CHECK(should_auto_fast_shift(true, false, 15.0f, 3, 4, 1, 6, 7700.0f, 8000.0f, 1.0f));
    // Sub-redline upshift (< 95% redline) is blocked so gunning it maximizes the current gear first.
    CHECK_FALSE(should_auto_fast_shift(true, false, 15.0f, 3, 4, 1, 6, 7000.0f, 8000.0f, 1.0f));
    // Hold Gear on Coast always blocks fast upshifts.
    CHECK_FALSE(should_auto_fast_shift(true, true, 15.0f, 3, 4, 1, 6, 7800.0f, 8000.0f, 1.0f));
    // Downshifts only fast-shift on genuine firm-throttle kickdowns (>= 70% gas), never while coasting.
    CHECK(should_auto_fast_shift(true, false, 15.0f, 5, 4, 1, 6, 4000.0f, 8000.0f, 0.90f));
    CHECK_FALSE(should_auto_fast_shift(true, true, 15.0f, 5, 4, 1, 6, 4000.0f, 8000.0f, 0.20f));
    // Disabled, low speed, or matching gear does not fire.
    CHECK_FALSE(should_auto_fast_shift(false, false, 15.0f, 3, 4, 1, 6, 7500.0f, 8000.0f, 1.0f));
    CHECK_FALSE(should_auto_fast_shift(true, false, 1.5f, 3, 4, 1, 6, 7500.0f, 8000.0f, 1.0f));
    CHECK_FALSE(should_auto_fast_shift(true, false, 15.0f, 3, 3, 1, 6, 7500.0f, 8000.0f, 1.0f));
}

TEST_CASE("auto_hold_gear INI parsing supports booleans and legacy enum strings") {
    {
        const auto r = mt::parse_config("auto_hold_gear = false\n");
        CHECK(r.warnings.empty());
        CHECK_FALSE(r.config.auto_hold_gear);
    }
    {
        const auto r = mt::parse_config("auto_hold_gear = true\n");
        CHECK(r.warnings.empty());
        CHECK(r.config.auto_hold_gear);
    }
    {
        const auto r = mt::parse_config("auto_hold_gear = no_upshift\n");
        CHECK(r.warnings.empty());
        CHECK(r.config.auto_hold_gear);
    }
    {
        const auto r = mt::parse_config("auto_hold_gear = lock_gear\n");
        CHECK(r.warnings.empty());
        CHECK(r.config.auto_hold_gear);
    }
}

TEST_CASE("should_apply_gas_cap trims active gas and never injects positive gas off-throttle") {
    CHECK_FALSE(should_apply_gas_cap(0.45f, 0.0f));
    CHECK_FALSE(should_apply_gas_cap(0.0f, 0.0f));
    CHECK_FALSE(should_apply_gas_cap(0.45f, 0.40f));
    CHECK_FALSE(should_apply_gas_cap(1.0f, 1.0f));
    CHECK(should_apply_gas_cap(0.45f, 1.0f));
    CHECK(should_apply_gas_cap(0.0f, 0.8f));
}

TEST_CASE("toggling into Native Auto (Stock) clears all creep, limiter, launch, burnout, and assist overrides") {
    SharedState s;
    s.live_real_auto_mode.store(true);
    s.drive_mode.store(static_cast<std::uint8_t>(DriveMode::Manual));
    s.manual.store(true);
    s.creep_target_ms.store(kCreepFirstMs);
    s.creep_torque_scale.store(1.0f);
    s.limiter_throttle_cut.store(0.85f);
    s.free_rev_norm.store(0.6f);
    s.launch_staged.store(true);
    s.launch_ready.store(true);
    s.burnout_active.store(true);
    s.tcs_active.store(true);
    s.esc_active.store(true);
    s.yield_gear_lock.store(true);
    s.jake_active.store(true);
    s.temp_manual_gear.store(5);
    s.kb_soft_active.store(true);
    s.kb_throttle_cap.store(0.45f);

    s.toggle();  // Manual -> Stock (Native Auto)
    CHECK(s.current_drive_mode() == DriveMode::Stock);
    CHECK_FALSE(s.manual.load());
    CHECK(s.creep_target_ms.load() == 0.0f);
    CHECK(s.creep_torque_scale.load() == 0.0f);
    CHECK(s.limiter_throttle_cut.load() == 0.0f);
    CHECK(s.free_rev_norm.load() == 0.0f);
    CHECK_FALSE(s.launch_staged.load());
    CHECK_FALSE(s.launch_ready.load());
    CHECK_FALSE(s.burnout_active.load());
    CHECK_FALSE(s.tcs_active.load());
    CHECK_FALSE(s.esc_active.load());
    CHECK_FALSE(s.yield_gear_lock.load());
    CHECK_FALSE(s.jake_active.load());
    CHECK(s.temp_manual_gear.load() == 0);
    CHECK_FALSE(s.kb_soft_active.load());
    CHECK(s.kb_throttle_cap.load() == doctest::Approx(1.0f));
}

TEST_CASE("transform_gameinput_keys prevents stop-revving and gives W=gas / S=brake parity in reverse") {
    const GameInputKeyEntry kW{0x11u, 0u, 'W', false};
    const GameInputKeyEntry kS{0x1Fu, 0u, 'S', false};
    const GameInputKeyEntry kA{0x1Eu, 0u, 'A', false};
    const GameInputKeyEntry kSpace{0x39u, 0u, 0x20u, false};

    auto run = [](std::vector<GameInputKeyEntry> in, const KbKeyRoute& r) {
        const std::size_t n = transform_gameinput_keys(in.data(), in.size(), r);
        in.resize(n);
        return in;
    };

    // Inactive (Native Auto / motorcycle / paused): complete passthrough.
    {
        KbKeyRoute off{};
        off.active = false;
        CHECK(run({kA, kS}, off) == std::vector<GameInputKeyEntry>{kA, kS});
    }

    // Forward gear moving forward > stop_thresh: S passes through natively for normal braking.
    {
        KbKeyRoute r{};
        r.active = true;
        r.road_speed_ms = 5.0f;
        r.forward_speed_ms = 5.0f;
        CHECK(run({kA, kS}, r) == std::vector<GameInputKeyEntry>{kA, kS});
    }

    // Forward gear stopped or below stop_thresh: drops S while preserving steering/other keys.
    {
        KbKeyRoute r{};
        r.active = true;
        r.road_speed_ms = 0.0f;
        r.forward_speed_ms = 0.0f;
        CHECK(run({kA, kS, kSpace}, r) == std::vector<GameInputKeyEntry>{kA, kSpace});
        r.road_speed_ms = 0.80f;
        r.forward_speed_ms = 0.80f;
        CHECK(run({kS}, r).empty());
    }

    // Forward gear rolling backward (slope or Native Auto R -> Real Auto D): drops S.
    {
        KbKeyRoute r{};
        r.active = true;
        r.road_speed_ms = 3.0f;
        r.forward_speed_ms = -3.0f;
        CHECK(run({kS}, r).empty());
    }

    // Active standing burnout (two-pedal): preserves both W and S.
    {
        KbKeyRoute r{};
        r.active = true;
        r.burnout_active = true;
        r.road_speed_ms = 0.0f;
        r.forward_speed_ms = 0.0f;
        CHECK(run({kW, kS}, r) == std::vector<GameInputKeyEntry>{kW, kS});
    }

    // Park: drops S while keeping W for free-revving.
    {
        KbKeyRoute r{};
        r.active = true;
        r.parked = true;
        CHECK(run({kS}, r).empty());
        CHECK(run({kW, kS}, r) == std::vector<GameInputKeyEntry>{kW});
    }

    // Reverse gear + W: rewrites W -> S so gas drives smoothly backwards; other keys untouched.
    {
        KbKeyRoute r{};
        r.active = true;
        r.in_reverse = true;
        r.road_speed_ms = 0.0f;
        r.forward_speed_ms = 0.0f;
        CHECK(run({kA, kW}, r) == std::vector<GameInputKeyEntry>{kA, kS});
    }

    // Reverse gear + S moving fast backward (> 1.5 m/s): rewrites S -> W for native braking.
    {
        KbKeyRoute r{};
        r.active = true;
        r.in_reverse = true;
        r.road_speed_ms = 4.0f;
        r.forward_speed_ms = -4.0f;
        CHECK(run({kA, kS}, r) == std::vector<GameInputKeyEntry>{kA, kW});
    }

    // Reverse gear + S slowing below threshold or stopped: drops both S and W for calm idle stop,
    // and zeroes dropped tail entries so callers bounding by a stale key count stop immediately.
    {
        KbKeyRoute r{};
        r.active = true;
        r.in_reverse = true;
        r.road_speed_ms = 1.0f;
        r.forward_speed_ms = -1.0f;
        CHECK(run({kS}, r).empty());
        r.road_speed_ms = 0.0f;
        r.forward_speed_ms = 0.0f;
        std::vector<GameInputKeyEntry> buf{kW, kS, kA};
        const std::size_t kept = transform_gameinput_keys(buf.data(), buf.size(), r);
        REQUIRE(kept == 1u);
        CHECK(buf[0] == kA);
        CHECK(buf[1] == GameInputKeyEntry{});
        CHECK(buf[2] == GameInputKeyEntry{});
    }
}

TEST_CASE("soft throttle cap applies after burnout detection so 45% cap never blocks burnout staging") {
    // Two-Pedal burnout with 45% soft throttle active: passes both LT and full RT through.
    const TriggerOut tp = route_manual_triggers(32767, 32767, false, 0.0f, 0, false, false, 0.0f, true, true, 0.45f);
    CHECK(tp == TriggerOut{32767, 32767});

    // Normal forward driving with 45% soft throttle active (no burnout): caps RT to ~45%.
    const TriggerOut normal = route_manual_triggers(0, 32767, false, 5.0f, 0, false, false, 5.0f, false, true, 0.45f);
    CHECK(normal.lt == 0);
    CHECK(normal.rt == static_cast<std::int16_t>(0.45f * 32767.0f + 0.5f));
}

TEST_CASE("resolve_display_gear DriveMode overload matches HUD and NativeTransmission_GetDriverGear parity") {
    // Stock Auto: normalizes Neutral (0) and stale Park (-2) to 1; preserves Reverse and forward gears.
    CHECK(resolve_display_gear(DriveMode::Stock, true, false, false, false, 0) == 1);
    CHECK(resolve_display_gear(DriveMode::Stock, false, true, false, false, -2) == 1);
    CHECK(resolve_display_gear(DriveMode::Stock, true, false, true, false, -1) == -1);
    CHECK(resolve_display_gear(DriveMode::Stock, true, false, false, false, 4) == 4);

    // Real Auto (PRND): reports Park (-2), Neutral (0), Reverse (-1), and Drive (1..N), including when stalled.
    CHECK(resolve_display_gear(DriveMode::RealAuto, false, true, false, false, 1) == -2);
    CHECK(resolve_display_gear(DriveMode::RealAuto, false, false, false, true, 1) == 0);
    CHECK(resolve_display_gear(DriveMode::RealAuto, false, false, true, false, 0) == -1);
    CHECK(resolve_display_gear(DriveMode::RealAuto, false, false, false, false, 0) == 1);
    CHECK(resolve_display_gear(DriveMode::RealAuto, true, false, false, false, 5) == 5);

    // Manual: reports Park (-2), Neutral (0) even when engine off / !driving, Reverse (-1), and forward gears.
    CHECK(resolve_display_gear(DriveMode::Manual, false, true, false, false, 1) == -2);
    CHECK(resolve_display_gear(DriveMode::Manual, false, false, false, true, 0) == 0);
    CHECK(resolve_display_gear(DriveMode::Manual, false, false, true, false, 0) == -1);
    CHECK(resolve_display_gear(DriveMode::Manual, false, false, false, false, 3) == 3);
    CHECK(resolve_display_gear(DriveMode::Manual, false, false, false, false, 0) == 1);
}

TEST_CASE("Real Auto Sport mode (PRNDS) steps cleanly between D and S and clamps when disabled") {
    const auto d = static_cast<std::int8_t>(PrndPos::Drive);
    const auto s_pos = static_cast<std::int8_t>(PrndPos::Sport);
    const auto p = static_cast<std::int8_t>(PrndPos::Park);

    // Sport disabled: Shift Up from D stays in D.
    CHECK(SharedState::step_real_auto_prnd(d, +1, false, 5.0f, false, false) == d);
    // Sport enabled: Shift Up from D enters S; another Shift Up clamps at S; Shift Down returns to D.
    CHECK(SharedState::step_real_auto_prnd(d, +1, false, 5.0f, false, true) == s_pos);
    CHECK(SharedState::step_real_auto_prnd(s_pos, +1, false, 5.0f, false, true) == s_pos);
    CHECK(SharedState::step_real_auto_prnd(s_pos, -1, false, 5.0f, false, true) == d);
    // From Park, Shift Up goes to D first (not jumping straight to S).
    CHECK(SharedState::step_real_auto_prnd(p, +1, false, 0.0f, false, true) == d);
    // Disabling Sport while currently in S immediately clamps back to D.
    CHECK(SharedState::step_real_auto_prnd(s_pos, 0, false, 5.0f, false, false) == d);

    // Toggling out of Real Auto into Stock clears sport_active.
    SharedState st;
    st.live_real_auto_mode.store(true);
    st.live_auto_sport_mode.store(true);
    st.drive_mode.store(static_cast<std::uint8_t>(DriveMode::RealAuto));
    st.sport_active.store(true);
    st.toggle();  // RealAuto -> Manual
    st.toggle();  // Manual -> Stock
    CHECK_FALSE(st.sport_active.load());

    // Shift & coast-hold policy:
    // Sport Off -> Drive (D) uses user toggles directly.
    CHECK(resolve_real_auto_shift_policy(false, false, true, true) == RealAutoShiftPolicy{true, true});
    CHECK(resolve_real_auto_shift_policy(false, false, false, true) == RealAutoShiftPolicy{false, true});
    // Sport On + Drive (D) -> calm stock-like automatic (no fast shifts or coast hold).
    CHECK(resolve_real_auto_shift_policy(true, false, true, true) == RealAutoShiftPolicy{false, false});
    // Sport On + Sport (S) -> fast shifts + powerband hold.
    CHECK(resolve_real_auto_shift_policy(true, true, false, false) == RealAutoShiftPolicy{true, true});

    // Hold Gear on Coast: holds off-gas, under light cruise throttle, AND while pulling through 2nd+
    // until RPM reaches 97% redline (maximizing the current gear before upshifting).
    CHECK(should_hold_auto_gear(true, 0.0f, 0.0f, 0.0f, 15.0f, 3, 1, 6, 4000.0f, 8000.0f));
    CHECK(should_hold_auto_gear(true, 0.25f, 0.25f, 0.0f, 20.0f, 3, 1, 6, 5200.0f, 8000.0f));
    CHECK(should_hold_auto_gear(true, 0.90f, 0.90f, 0.0f, 20.0f, 4, 1, 6, 7200.0f, 8000.0f));
    CHECK_FALSE(should_hold_auto_gear(true, 0.90f, 0.90f, 0.0f, 20.0f, 4, 1, 6, 7850.0f, 8000.0f));
    CHECK(should_hold_auto_gear(true, 0.25f, 0.25f, 0.0f, 10.0f, 1, 1, 6, 4000.0f, 8000.0f));
    CHECK_FALSE(should_hold_auto_gear(true, 0.25f, 0.25f, 0.0f, 10.0f, 1, 1, 6, 6200.0f, 8000.0f));
}

TEST_CASE("step_coast_idle_rpm_cap pins standstill idle and glides higher RPM smoothly down to idle") {
    float cap = 0.0f;
    // Inactive clears cap.
    CHECK(step_coast_idle_rpm_cap(false, 2000.0f, 850.0f, 0.016f, cap) == 0.0f);
    CHECK(cap == 0.0f);

    // At idle already: stays pinned right at factory idle RPM (never revs up to 2k).
    CHECK(step_coast_idle_rpm_cap(true, 820.0f, 850.0f, 0.016f, cap) == doctest::Approx(850.0f));
    CHECK(step_coast_idle_rpm_cap(true, 1800.0f, 850.0f, 0.016f, cap) == doctest::Approx(850.0f));

    // Entering from higher RPM (e.g. D -> N on a slope at 3500 RPM): glides smoothly at 4000 RPM/s to idle.
    cap = 0.0f;
    CHECK(step_coast_idle_rpm_cap(true, 3500.0f, 850.0f, 0.016f, cap) == doctest::Approx(3500.0f));
    CHECK(step_coast_idle_rpm_cap(true, 3400.0f, 850.0f, 0.1f, cap) == doctest::Approx(3100.0f));
    for (int i = 0; i < 10; ++i) {
        (void)step_coast_idle_rpm_cap(true, 3000.0f, 850.0f, 0.1f, cap);
    }
    CHECK(cap == doctest::Approx(850.0f));
    CHECK(step_coast_idle_rpm_cap(false, 850.0f, 850.0f, 0.016f, cap) == 0.0f);
}

TEST_CASE("step_backward_free_rev_rpm climbs smoothly toward throttle target and yields off-gas") {
    CHECK(step_backward_free_rev_rpm(false, 1.0f, 900.0f, 850.0f, 9500.0f, 0.016f) == 0.0f);
    CHECK(step_backward_free_rev_rpm(true, 0.02f, 900.0f, 850.0f, 9500.0f, 0.016f) == 0.0f);
    const float next = step_backward_free_rev_rpm(true, 1.0f, 900.0f, 850.0f, 9500.0f, 0.016f);
    CHECK(next > 1050.0f);
    CHECK(next < 1400.0f);
    // Already at or above throttle target yields cleanly.
    CHECK(step_backward_free_rev_rpm(true, 0.5f, 6000.0f, 850.0f, 9500.0f, 0.016f) == 0.0f);
}
