#include <doctest/doctest.h>

#include <algorithm>

#include "core/pause_menu_logic.hpp"

using namespace mt;

namespace {
bool select_row_in_tab(PauseMenuState& st, PauseTab tab, PauseRow target) {
    st.select_tab(static_cast<std::size_t>(tab));
    const auto rows = st.visible_rows();
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (rows[i] == target) {
            st.selected = i;
            return true;
        }
    }
    return false;
}
}  // namespace

TEST_CASE("pause_menu config flag is enabled by default and can be turned off") {
    CHECK(parse_config("").config.pause_menu);
    const auto off = parse_config("pause_menu = false\n");
    CHECK(off.warnings.empty());
    CHECK_FALSE(off.config.pause_menu);
}

TEST_CASE("PauseMenuState navigates 5 tabs, applies progressive disclosure, and resets defaults") {
    PauseMenuState st;
    Config c;
    st.open_with(c);
    CHECK(st.open);
    CHECK(st.active_tab == 0u);
    CHECK(st.selected == 0u);

    // NextTab / PrevTab wrap across all 5 tabs
    st.apply(PauseAction{PauseActionKind::NextTab, false});
    CHECK(st.active_tab == 1u);
    st.apply(PauseAction{PauseActionKind::PrevTab, false});
    CHECK(st.active_tab == 0u);
    st.apply(PauseAction{PauseActionKind::PrevTab, false});
    CHECK(st.active_tab == kPauseTabCount - 1u);

    // Progressive disclosure on Performance tab: LaunchRpmPct hidden until LaunchControl != Off
    st.select_tab(static_cast<std::size_t>(PauseTab::Performance));
    auto perf_rows = st.visible_rows();
    CHECK(std::find(perf_rows.begin(), perf_rows.end(), PauseRow::LaunchRpmPct) == perf_rows.end());
    REQUIRE(select_row_in_tab(st, PauseTab::Performance, PauseRow::LaunchControl));
    st.apply(PauseAction{PauseActionKind::Right, false});
    CHECK(st.cfg.launch_control == LaunchMode::Classic);
    perf_rows = st.visible_rows();
    CHECK(std::find(perf_rows.begin(), perf_rows.end(), PauseRow::LaunchRpmPct) != perf_rows.end());

    // Cycle StartMode (Native Auto -> Real Auto -> Manual) and toggle AutoBrakeLights on Transmission tab
    REQUIRE(select_row_in_tab(st, PauseTab::Transmission, PauseRow::StartManual));
    st.apply(PauseAction{PauseActionKind::Accept, false});
    CHECK(st.cfg.start_mode == StartMode::RealAuto);
    CHECK_FALSE(st.cfg.start_manual);
    st.apply(PauseAction{PauseActionKind::Accept, false});
    CHECK(st.cfg.start_mode == StartMode::Manual);
    CHECK(st.cfg.start_manual);
    CHECK(st.dirty);

    REQUIRE(select_row_in_tab(st, PauseTab::Transmission, PauseRow::AutoBrakeLights));
    CHECK(st.value_label(PauseRow::AutoBrakeLights, false) == "On");
    CHECK(pause_row_meta(PauseRow::AutoParkServiceMenu).label == "Auto-Park at Gas Station");
    st.apply(PauseAction{PauseActionKind::Accept, false});
    CHECK_FALSE(st.cfg.auto_brake_lights);
    CHECK(st.value_label(PauseRow::AutoBrakeLights, false) == "Off");

    // HUD & Gauges tab: SpeedUnit & HudStartMode
    REQUIRE(select_row_in_tab(st, PauseTab::HudGauges, PauseRow::SpeedUnit));
    st.apply(PauseAction{PauseActionKind::Right, false});
    CHECK(st.cfg.speed_unit == SpeedUnit::Kmh);
    CHECK(st.value_label(PauseRow::SpeedUnit, false) == "KM/H");

    REQUIRE(select_row_in_tab(st, PauseTab::HudGauges, PauseRow::HudStartMode));
    st.apply(PauseAction{PauseActionKind::Right, false});
    CHECK(st.cfg.hud_start_mode == GaugeMode::GearOnly);

    // Fast step ShiftThrottleCutMs (+50ms) and drag OverRevLimit to Off
    REQUIRE(select_row_in_tab(st, PauseTab::Transmission, PauseRow::ShiftThrottleCutMs));
    st.apply(PauseAction{PauseActionKind::Right, true});
    CHECK(st.cfg.shift_throttle_cut_ms == 170u);

    st.set_slider_fraction(PauseRow::OverRevLimit, 0.0f);
    CHECK(st.cfg.over_rev_limit == 0.0f);
    CHECK(st.value_label(PauseRow::OverRevLimit, false) == "Off");

    // Reset to Defaults on System tab
    REQUIRE(select_row_in_tab(st, PauseTab::System, PauseRow::ResetDefaults));
    st.apply(PauseAction{PauseActionKind::Accept, false});
    CHECK_FALSE(st.cfg.start_manual);
    CHECK(st.cfg.auto_brake_lights);
    CHECK(st.cfg.speed_unit == SpeedUnit::Mph);
    CHECK(st.cfg.hud_start_mode == GaugeMode::Full);
    CHECK(st.cfg.launch_control == LaunchMode::Off);
    CHECK(st.cfg.shift_throttle_cut_ms == 120u);
    CHECK(st.cfg.over_rev_limit == doctest::Approx(game::kOverRevLimit));
}

TEST_CASE("update_ini_from_pause_state preserves comments and round-trips through parse_config") {
    const std::string_view orig =
        "; top comment\r\n"
        "[NativeTransmission]\r\n"
        "pause_menu = true\r\n"
        "speed_unit = mph ; inline\r\n"
        "hud_start_mode = verbose\r\n"
        "shift_throttle_cut_ms = 120\r\n"
        "over_rev_limit = 1.15\r\n";
    PauseMenuState st;
    st.open_with(Config{});
    st.cfg.start_manual = true;
    st.cfg.auto_brake_lights = false;
    st.cfg.speed_unit = SpeedUnit::Kmh;
    st.cfg.hud_start_mode = GaugeMode::Off;
    st.cfg.shift_throttle_cut_ms = 90;
    st.cfg.over_rev_limit = 0.0f;
    st.cfg.creep_strength = 1.4f;
    st.cfg.launch_control = LaunchMode::Sport;
    st.cfg.overrun_burble = true;
    st.cfg.exhaust_dynamics = ExhaustReverbMode::Loud;
    st.cfg.exhaust_flames = ExhaustFlameMode::Backfire;
    st.cfg.tcs_mode = AssistLevel::Sport;
    st.cfg.hud_boost_gauge = true;

    const std::string updated = update_ini_from_pause_state(orig, st);
    CHECK(updated.find("; top comment") != std::string::npos);
    CHECK(updated.find("; inline") != std::string::npos);

    const ConfigResult parsed = parse_config(updated);
    CHECK(parsed.warnings.empty());
    CHECK(parsed.config.pause_menu);
    CHECK(parsed.config.start_manual);
    CHECK_FALSE(parsed.config.auto_brake_lights);
    CHECK(parsed.config.speed_unit == SpeedUnit::Kmh);
    CHECK(parsed.config.hud_start_mode == GaugeMode::Off);
    CHECK(parsed.config.shift_throttle_cut_ms == 90u);
    CHECK(parsed.config.over_rev_limit == 0.0f);
    CHECK(parsed.config.creep_strength == doctest::Approx(1.4f));
    CHECK(parsed.config.launch_control == LaunchMode::Sport);
    CHECK(parsed.config.overrun_burble);
    CHECK(parsed.config.exhaust_dynamics == ExhaustReverbMode::Loud);
    CHECK(parsed.config.exhaust_flames == ExhaustFlameMode::Backfire);
    CHECK(parsed.config.tcs_mode == AssistLevel::Sport);
    CHECK(parsed.config.hud_boost_gauge);
}

TEST_CASE("update_ini_from_pause_state preserves leading UTF-8 BOM without duplicating line-1 keys") {
    const std::string_view bom_ini =
        "\xEF\xBB\xBF"
        "start_mode = native_auto\r\n"
        "speed_unit = mph\r\n";
    PauseMenuState st;
    st.open_with(Config{});
    st.cfg.start_mode = StartMode::Manual;
    st.cfg.start_manual = true;
    st.cfg.speed_unit = SpeedUnit::Kmh;

    const std::string updated = update_ini_from_pause_state(bom_ini, st);
    CHECK(updated.starts_with("\xEF\xBB\xBFstart_mode = manual\r\n"));
    CHECK(updated.find("start_mode = native_auto") == std::string::npos);

    const ConfigResult parsed = parse_config(updated);
    CHECK(parsed.warnings.empty());
    CHECK(parsed.config.start_mode == StartMode::Manual);
    CHECK(parsed.config.start_manual);
    CHECK(parsed.config.speed_unit == SpeedUnit::Kmh);
}

TEST_CASE("Speedometer toggle and live Controls rebinding round-trip cleanly") {
    PauseMenuState st;
    st.open_with(Config{});
    CHECK(st.cfg.hud_speedometer);

    // Toggle Show Speedometer off on HUD & Gauges tab
    REQUIRE(select_row_in_tab(st, PauseTab::HudGauges, PauseRow::HudSpeedometer));
    st.apply(PauseAction{PauseActionKind::Accept, false});
    CHECK_FALSE(st.cfg.hud_speedometer);

    // Controller-aware labels on Controls tab (Xbox vs PlayStation vs Switch)
    CHECK(st.value_label(PauseRow::PadShiftUp, true, 0) == "X");
    CHECK(st.value_label(PauseRow::PadShiftUp, true, 1) == "Square");
    CHECK(st.value_label(PauseRow::PadShiftUp, true, 2) == "Y");
    CHECK(st.value_label(PauseRow::PadClutch, true, 1) == "L1");
    CHECK(st.value_label(PauseRow::PadClutch, true, 2) == "L");

    // Rebind PadShiftUp and verify it never clashes with PadShiftDown
    REQUIRE(select_row_in_tab(st, PauseTab::System, PauseRow::PadShiftUp));
    const std::uint32_t orig_up = st.cfg.shift_up;
    st.apply(PauseAction{PauseActionKind::Right, false});
    CHECK(st.cfg.shift_up != orig_up);
    CHECK(st.cfg.shift_up != st.cfg.shift_down);

    // INI round-trip preserves hud_speedometer and rebound controls
    const std::string updated = update_ini_from_pause_state("", st);
    const ConfigResult parsed = parse_config(updated);
    CHECK(parsed.warnings.empty());
    CHECK_FALSE(parsed.config.hud_speedometer);
    CHECK(parsed.config.shift_up == st.cfg.shift_up);
}

TEST_CASE("ExhaustPops reveals nested tunables and 3-mode Real Auto cycles cleanly") {
    PauseMenuState st;
    st.open_with(Config{});
    st.select_tab(static_cast<std::size_t>(PauseTab::Exhaust));
    auto rows = st.visible_rows();
    CHECK(std::find(rows.begin(), rows.end(), PauseRow::ExhaustPopMinRpm) == rows.end());
    REQUIRE(select_row_in_tab(st, PauseTab::Exhaust, PauseRow::ExhaustPops));
    st.apply(PauseAction{PauseActionKind::Accept, false});
    rows = st.visible_rows();
    CHECK(std::find(rows.begin(), rows.end(), PauseRow::ExhaustPopMinRpm) != rows.end());
    CHECK(std::find(rows.begin(), rows.end(), PauseRow::ExhaustPopChance) != rows.end());
    CHECK(pause_row_meta(PauseRow::ExhaustPopMinRpm).is_nested);
    CHECK(pause_row_meta(PauseRow::ExhaustPopChance).is_nested);

    SharedState s;
    s.live_real_auto_mode.store(true);
    CHECK(s.current_drive_mode() == DriveMode::Stock);
    s.toggle();
    CHECK(s.current_drive_mode() == DriveMode::RealAuto);
    CHECK_FALSE(s.manual.load());
    // Pre-drive PRND shifting: taps move D -> N -> R (never dropping into P); hold (park_req) enters P.
    s.pending.store(-1);
    s.step_pre_drive_shift(0.0f);
    CHECK(s.neutral_gear.load());
    CHECK(s.gear.load() == 0);
    s.pending.store(-1);
    s.step_pre_drive_shift(0.0f);
    CHECK(s.in_reverse.load());
    CHECK(s.gear.load() == -1);
    s.pending.store(-1);
    s.step_pre_drive_shift(0.0f);
    CHECK(s.in_reverse.load());  // tap down in R stays in R
    CHECK_FALSE(s.parked.load());
    s.park_req.store(true);
    s.step_pre_drive_shift(0.0f);
    CHECK(s.parked.load());
    CHECK(s.gear.load() == -2);
    s.pending.store(1);
    s.step_pre_drive_shift(0.0f);
    CHECK_FALSE(s.parked.load());
    CHECK(s.gear.load() == 1);  // tap up from P enters Drive
    s.toggle();
    CHECK(s.current_drive_mode() == DriveMode::Manual);
    CHECK(s.manual.load());
    s.toggle();
    CHECK(s.current_drive_mode() == DriveMode::Stock);
}

TEST_CASE("All 5 tabs, dependent sub-rows, metadata, labels, sliders, and resets stay valid") {
    PauseMenuState st;
    Config rich;
    rich.idle_creep = true;
    rich.shift_throttle_cut = true;
    rich.launch_control = LaunchMode::Sport;
    rich.exhaust_pops = true;
    rich.overrun_burble = true;
    rich.exhaust_flames = ExhaustFlameMode::Backfire;
    rich.engine_damage = true;
    rich.plane_throttle_hold = true;
    rich.kb_soft_throttle = true;
    rich.hud_fuel_gauge = true;
    rich.hud_engine_sensors = true;
    rich.hud_speed_x = 40.0f;
    rich.hud_speed_y = 80.0f;
    rich.hud_boost_x = 50.0f;
    rich.hud_boost_y = 50.0f;
    st.open_with(rich);

    for (std::size_t t = 0; t < kPauseTabCount; ++t) {
        CHECK_FALSE(pause_tab_label(static_cast<PauseTab>(t)).empty());
        st.select_tab(t);
        const auto rows = st.visible_rows();
        REQUIRE_FALSE(rows.empty());
        for (PauseRow row : rows) {
            const PauseRowMeta meta = pause_row_meta(row);
            CHECK_FALSE(meta.label.empty());
            CHECK_FALSE(st.value_label(row, true, 0).empty());
            CHECK_FALSE(st.value_label(row, false, 0).empty());
            if (meta.is_slider || is_pixel_stepper_row(row)) {
                st.set_slider_fraction(row, 0.5f);
                const float f = st.slider_fraction(row);
                CHECK(f >= 0.0f);
                CHECK(f <= 1.0f);
            }
            if (meta.is_toggle) {
                (void)st.toggle_value(row);
            }
            if (meta.is_selector) {
                const auto ch = st.selector_position(row);
                CHECK(ch.second <= 64u);
            }
            st.selected = static_cast<std::size_t>(std::find(rows.begin(), rows.end(), row) - rows.begin());
            st.apply(PauseAction{PauseActionKind::Right, false});
            st.apply(PauseAction{PauseActionKind::Left, false});
            st.apply(PauseAction{PauseActionKind::ResetRow, false});
        }
    }

    // Exercise HUD Layout & Positions submenu rows + pixel steppers + reset all.
    st.open_with(rich);
    st.select_tab(static_cast<std::size_t>(PauseTab::HudGauges));
    REQUIRE(select_row_in_tab(st, PauseTab::HudGauges, PauseRow::HudEditPositions));
    st.apply(PauseAction{PauseActionKind::Accept, false});
    const auto pos_rows = st.visible_rows();
    REQUIRE_FALSE(pos_rows.empty());
    for (PauseRow row : pos_rows) {
        CHECK_FALSE(pause_row_meta(row).label.empty());
        CHECK_FALSE(st.value_label(row, true, 0).empty());
        if (is_pixel_stepper_row(row)) {
            st.set_slider_fraction(row, 0.4f);
            CHECK(st.slider_fraction(row) >= 0.0f);
        }
        st.selected = static_cast<std::size_t>(std::find(pos_rows.begin(), pos_rows.end(), row) - pos_rows.begin());
        st.apply(PauseAction{PauseActionKind::Right, true});
        st.apply(PauseAction{PauseActionKind::Left, false});
        st.apply(PauseAction{PauseActionKind::ResetRow, false});
    }
    const std::string out_ini = update_ini_from_pause_state("", st);
    CHECK_FALSE(out_ini.empty());
}

TEST_CASE("Every bindable key in Pause Menu formats cleanly without '?' and round-trips through INI") {
    PauseMenuState st;
    st.open_with(Config{});
    REQUIRE(select_row_in_tab(st, PauseTab::System, PauseRow::KeyShiftUp));
    const auto [start_pos, total] = st.selector_position(PauseRow::KeyShiftUp);
    CHECK(total >= 15u);
    (void)start_pos;
    bool saw_mouse4 = false;
    bool saw_mouse5 = false;
    for (std::size_t i = 0; i < total; ++i) {
        const std::string lbl = st.value_label(PauseRow::KeyShiftUp, false);
        CHECK(lbl != "?");
        CHECK_FALSE(lbl.empty());
        if (lbl == "Mouse4") saw_mouse4 = true;
        if (lbl == "Mouse5") saw_mouse5 = true;
        const auto parsed = parse_config(update_ini_from_pause_state("", st));
        CHECK(parsed.warnings.empty());
        CHECK(parsed.config.keys.up == st.cfg.keys.up);
        st.apply(PauseAction{PauseActionKind::Right, false});
    }
    CHECK(saw_mouse4);
    CHECK(saw_mouse5);

    // Progressive disclosure: KbSoftThrottleCap and PlaneThrottlePreset hide when Off and show when On.
    st.open_with(Config{});
    st.select_tab(static_cast<std::size_t>(PauseTab::System));
    auto sys_rows = st.visible_rows();
    CHECK(std::find(sys_rows.begin(), sys_rows.end(), PauseRow::KeyPark) != sys_rows.end());
    CHECK(std::find(sys_rows.begin(), sys_rows.end(), PauseRow::KbSoftThrottleCap) == sys_rows.end());
    REQUIRE(select_row_in_tab(st, PauseTab::System, PauseRow::KbSoftThrottle));
    st.apply(PauseAction{PauseActionKind::Accept, false});
    sys_rows = st.visible_rows();
    CHECK(std::find(sys_rows.begin(), sys_rows.end(), PauseRow::KbSoftThrottleCap) != sys_rows.end());

    st.select_tab(static_cast<std::size_t>(PauseTab::Assists));
    auto ast_rows = st.visible_rows();
    CHECK(std::find(ast_rows.begin(), ast_rows.end(), PauseRow::PlaneThrottlePreset) == ast_rows.end());
    REQUIRE(select_row_in_tab(st, PauseTab::Assists, PauseRow::PlaneThrottleHold));
    st.apply(PauseAction{PauseActionKind::Accept, false});
    ast_rows = st.visible_rows();
    CHECK(std::find(ast_rows.begin(), ast_rows.end(), PauseRow::PlaneThrottlePreset) != ast_rows.end());

    const auto parsed = parse_config(update_ini_from_pause_state("", st));
    CHECK(parsed.warnings.empty());
    CHECK(parsed.config.kb_soft_throttle);
    CHECK(parsed.config.plane_throttle_hold);
}

TEST_CASE("BurbleMaxPops is exposed under OverrunBurble and every PauseRow enum is reachable") {
    PauseMenuState st;
    Config all_on;
    all_on.idle_creep = true;
    all_on.engine_braking = EngineBrakeMode::Realistic;
    all_on.brake_heat_fade = BrakeFadeMode::Realistic;
    all_on.shift_throttle_cut = true;
    all_on.launch_control = LaunchMode::Aggressive;
    all_on.exhaust_pops = true;
    all_on.exhaust_pop_max = 3;
    all_on.exhaust_pop_interval_random = true;
    all_on.overrun_burble = true;
    all_on.exhaust_flames = ExhaustFlameMode::Backfire;
    all_on.engine_damage = true;
    all_on.plane_throttle_hold = true;
    all_on.hud_fuel_gauge = true;
    all_on.hud_engine_sensors = true;
    all_on.kb_soft_throttle = true;
    all_on.hud_speed_x = 10.0f;
    all_on.hud_speed_y = 10.0f;
    all_on.hud_speed_unit_x = 10.0f;
    all_on.hud_speed_unit_y = 10.0f;
    all_on.hud_shift_light_x = 10.0f;
    all_on.hud_shift_light_y = 10.0f;
    all_on.hud_pedals_x = 10.0f;
    all_on.hud_pedals_y = 10.0f;
    all_on.hud_badges_x = 10.0f;
    all_on.hud_badges_y = 10.0f;
    all_on.hud_telemetry_x = 10.0f;
    all_on.hud_telemetry_y = 10.0f;
    all_on.hud_boost_x = 10.0f;
    all_on.hud_boost_y = 10.0f;
    all_on.hud_fuel_x = 10.0f;
    all_on.hud_fuel_y = 10.0f;
    all_on.hud_sensors_x = 10.0f;
    all_on.hud_sensors_y = 10.0f;
    all_on.hud_drift_x = 10.0f;
    all_on.hud_drift_y = 10.0f;
    all_on.hud_gforce_x = 10.0f;
    all_on.hud_gforce_y = 10.0f;
    all_on.hud_drag_x = 10.0f;
    all_on.hud_drag_y = 10.0f;
    all_on.hud_gear_only_x = 10.0f;
    all_on.hud_gear_only_y = 10.0f;
    st.open_with(all_on);

    std::vector<PauseRow> seen;
    for (std::size_t t = 0; t < kPauseTabCount; ++t) {
        st.select_tab(t);
        const auto rows = st.visible_rows();
        seen.insert(seen.end(), rows.begin(), rows.end());
    }
    st.hud_layout_mode = true;
    const auto pos_rows = st.visible_rows();
    seen.insert(seen.end(), pos_rows.begin(), pos_rows.end());

    // Fixed-interval branch hides min/max and exposes ExhaustPopIntervalMs.
    Config fixed_gap = all_on;
    fixed_gap.exhaust_pop_interval_random = false;
    PauseMenuState st_fixed;
    st_fixed.open_with(fixed_gap);
    st_fixed.select_tab(static_cast<std::size_t>(PauseTab::Exhaust));
    const auto fixed_rows = st_fixed.visible_rows();
    CHECK(std::find(fixed_rows.begin(), fixed_rows.end(), PauseRow::ExhaustPopIntervalMs) != fixed_rows.end());
    CHECK(std::find(fixed_rows.begin(), fixed_rows.end(), PauseRow::ExhaustPopIntervalRandom) != fixed_rows.end());
    CHECK(std::find(fixed_rows.begin(), fixed_rows.end(), PauseRow::ExhaustPopIntervalMinMs) == fixed_rows.end());
    CHECK(std::find(fixed_rows.begin(), fixed_rows.end(), PauseRow::ExhaustPopIntervalMaxMs) == fixed_rows.end());
    seen.insert(seen.end(), fixed_rows.begin(), fixed_rows.end());

    CHECK(std::find(seen.begin(), seen.end(), PauseRow::BurbleMaxPops) != seen.end());
    for (std::size_t i = 0; i <= static_cast<std::size_t>(PauseRow::ResetDefaults); ++i) {
        const auto row = static_cast<PauseRow>(i);
        CAPTURE(i);
        CHECK(std::find(seen.begin(), seen.end(), row) != seen.end());
    }
}

TEST_CASE("PauseMenuState hides DriveLab-deferred rows when DriveLab is detected") {
    PauseMenuState st;
    Config cfg;
    st.open_with(cfg);
    st.drivelab_detected = true;

    st.select_tab(static_cast<std::size_t>(PauseTab::Performance));
    const auto perf_rows = st.visible_rows();
    CHECK(std::find(perf_rows.begin(), perf_rows.end(), PauseRow::TyreHeat) == perf_rows.end());
    CHECK(std::find(perf_rows.begin(), perf_rows.end(), PauseRow::RearWheelSteering) == perf_rows.end());
    CHECK(std::find(perf_rows.begin(), perf_rows.end(), PauseRow::BrakeHeatFade) != perf_rows.end());

    st.select_tab(static_cast<std::size_t>(PauseTab::Assists));
    const auto assist_rows = st.visible_rows();
    CHECK(std::find(assist_rows.begin(), assist_rows.end(), PauseRow::DriftAssist) == assist_rows.end());
    CHECK(std::find(assist_rows.begin(), assist_rows.end(), PauseRow::TriggerGripFeedback) != assist_rows.end());

    CHECK(is_drivelab_deferred_row(PauseRow::TyreHeat));
    CHECK(is_drivelab_deferred_row(PauseRow::RearWheelSteering));
    CHECK(is_drivelab_deferred_row(PauseRow::DriftAssist));
    CHECK_FALSE(is_drivelab_deferred_row(PauseRow::TriggerGripFeedback));
    CHECK_FALSE(is_drivelab_deferred_row(PauseRow::BrakeHeatFade));
}

TEST_CASE("is_key_binding_row and key_binding_vk expose all keyboard/mouse binding rows for icon rendering") {
    PauseMenuState st;
    Config cfg;
    cfg.keys.up = key::kMouse4;
    cfg.keys.down = key::kMouse5;
    cfg.keys.park = key::kP;
    cfg.keys.clutch = key::kMinus;
    cfg.keys.toggle = key::kEquals;
    cfg.keys.gauge = key::kMouse3;
    st.open_with(cfg);

    CHECK(st.is_key_binding_row(PauseRow::KeyShiftUp));
    CHECK(st.is_key_binding_row(PauseRow::KeyShiftDown));
    CHECK(st.is_key_binding_row(PauseRow::KeyPark));
    CHECK(st.is_key_binding_row(PauseRow::KeyClutch));
    CHECK(st.is_key_binding_row(PauseRow::KeyToggle));
    CHECK(st.is_key_binding_row(PauseRow::KeyGauge));
    CHECK_FALSE(st.is_key_binding_row(PauseRow::PadShiftUp));
    CHECK_FALSE(st.is_key_binding_row(PauseRow::RealAutoMode));

    CHECK(st.key_binding_vk(PauseRow::KeyShiftUp) == key::kMouse4);
    CHECK(st.key_binding_vk(PauseRow::KeyShiftDown) == key::kMouse5);
    CHECK(st.key_binding_vk(PauseRow::KeyPark) == key::kP);
    CHECK(st.key_binding_vk(PauseRow::KeyClutch) == key::kMinus);
    CHECK(st.key_binding_vk(PauseRow::KeyToggle) == key::kEquals);
    CHECK(st.key_binding_vk(PauseRow::KeyGauge) == key::kMouse3);
    CHECK(st.key_binding_vk(PauseRow::PadShiftUp) == 0u);
}

TEST_CASE("is_menu_input_focused supports overlays while blocking alt-tab and minimized windows") {
    // Own game window foreground is always accepted.
    CHECK(is_menu_input_focused(true, 0x100u, 0u, false, false));
    // Alt-tabbed to an unrelated desktop window is blocked even when game is visible.
    CHECK_FALSE(is_menu_input_focused(false, 0x200u, 0u, false, true));
    // Minimized game window is blocked even behind an overlay or null foreground.
    CHECK_FALSE(is_menu_input_focused(false, 0x200u, 0x200u, true, false));
    CHECK_FALSE(is_menu_input_focused(false, 0u, 0u, false, false));
    // Visible unminimized game window behind a click-through/tool-window overlay or launch wrapper is accepted.
    CHECK(is_menu_input_focused(false, 0x300u, 0u, true, true));
    CHECK(is_menu_input_focused(false, 0x400u, 0x400u, false, true));
    CHECK(is_menu_input_focused(false, 0u, 0u, false, true));
    // Switching from the launch wrapper to a different non-overlay window is blocked.
    CHECK_FALSE(is_menu_input_focused(false, 0x500u, 0x400u, false, true));
}

TEST_CASE("filter_gameinput_fallback suppresses virtual keyboard mirrors when physical pad or keys are active") {
    using Pair = std::pair<std::uint16_t, bool>;
    CHECK(filter_gameinput_fallback(false, false, std::uint16_t{0x1000}, true) == Pair{std::uint16_t{0x1000}, true});
    CHECK(filter_gameinput_fallback(true, false, std::uint16_t{0x1000}, true) == Pair{std::uint16_t{0}, false});
    CHECK(filter_gameinput_fallback(false, true, std::uint16_t{0x1000}, true) == Pair{std::uint16_t{0}, false});
    CHECK(filter_gameinput_fallback(true, true, std::uint16_t{0x1000}, true) == Pair{std::uint16_t{0}, false});
}

TEST_CASE("PauseRow::AutoTempManual is visible in Transmission tab and toggles config.auto_temp_manual") {
    PauseMenuState st;
    st.open_with(Config{});
    const auto rows = st.visible_rows();
    const auto it = std::ranges::find(rows, PauseRow::AutoTempManual);
    REQUIRE(it != rows.end());
    st.selected = static_cast<std::size_t>(std::distance(rows.begin(), it));
    CHECK_FALSE(st.cfg.auto_temp_manual);
    CHECK_FALSE(st.toggle_value(PauseRow::AutoTempManual));
    st.apply(PauseAction{PauseActionKind::Accept, false});
    CHECK(st.cfg.auto_temp_manual);
    CHECK(st.toggle_value(PauseRow::AutoTempManual));
}

TEST_CASE("classify_sdl3_gamepad_type maps PlayStation and Switch families") {
    CHECK(classify_sdl3_gamepad_type(0) == 0);
    CHECK(classify_sdl3_gamepad_type(2) == 0);
    CHECK(classify_sdl3_gamepad_type(4) == 1);
    CHECK(classify_sdl3_gamepad_type(5) == 1);
    CHECK(classify_sdl3_gamepad_type(6) == 1);
    CHECK(classify_sdl3_gamepad_type(7) == 2);
    CHECK(classify_sdl3_gamepad_type(10) == 2);
}

TEST_CASE("every PauseRow description uses only known live-bound inline tokens") {
    Config cfg{};
    for (std::size_t i = 0; i < kPauseRowCount; ++i) {
        const auto row = static_cast<PauseRow>(i);
        for (bool is_pad : {false, true}) {
            const PauseRowDesc desc = resolve_pause_row_desc(cfg, row, is_pad);
            for (std::string_view line : {desc.desc1, desc.desc2}) {
                std::size_t pos = 0;
                while (pos < line.size()) {
                    const std::size_t open = line.find('{', pos);
                    if (open == std::string_view::npos) break;
                    const std::size_t close = line.find('}', open + 1);
                    REQUIRE(close != std::string_view::npos);
                    const std::string_view tok = line.substr(open + 1, close - open - 1);
                    CAPTURE(i);
                    CAPTURE(is_pad);
                    CAPTURE(std::string(tok));
                    CHECK(is_known_inline_token(tok));
                    const InlineToken resolved = resolve_inline_token(tok, is_pad, 0, cfg);
                    CHECK_FALSE(resolved.keycap.empty());
                    pos = close + 1;
                }
            }
        }
    }
}

TEST_CASE("resolve_inline_token adapts face buttons and triggers across gamepad families") {
    Config cfg{};
    CHECK(resolve_inline_token("accept", false, 0, cfg).keycap == "Enter");
    CHECK(resolve_inline_token("accept", true, 0, cfg).keycap == "A");
    CHECK(resolve_inline_token("accept", true, 1, cfg).keycap == "X");
    CHECK(resolve_inline_token("accept", true, 2, cfg).keycap == "B");
    CHECK(resolve_inline_token("throttle", true, 0, cfg).keycap == "RT");
    CHECK(resolve_inline_token("throttle", true, 1, cfg).keycap == "R2");
    CHECK(resolve_inline_token("throttle", true, 2, cfg).keycap == "ZR");
    CHECK(resolve_inline_token("brake", false, 0, cfg).keycap == "S");
    CHECK(resolve_inline_token("fast_step", false, 0, cfg).keycap == "Shift");
    CHECK(resolve_inline_token("fast_step", true, 1, cfg).keycap == "X");
}
