#include <doctest/doctest.h>

#include "core/config.hpp"
#include "core/keyboard.hpp"

using namespace mt;

namespace {

constexpr ShiftContext kManual{true, true, true};
constexpr ShiftContext kAuto{true, true, false};
constexpr ShiftContext kParked{false, true, true};  // in a car, gearbox not found (yet)
constexpr ShiftContext kOnFoot{false, false, true};

KeysDown up() {
    return {true, false, false, false};
}
KeysDown down() {
    return {false, true, false, false};
}
KeysDown clutch() {
    return {false, false, true, false};
}
KeysDown toggle() {
    return {false, false, false, true};
}
KeysDown gauge() {
    return {false, false, false, false, true};
}

constexpr ShiftContext kInCarGauge{false, true, false, true};  // in a car, automatic, gearbox not found
constexpr ShiftContext kOnFootGauge{false, false, false, true};
constexpr ShiftContext kNoGauge{true, true, true, false};

}  // namespace

TEST_CASE("key names: letters, digits, F keys and punctuation, both ways") {
    CHECK(parse_key("[") == key::kLBracket);
    CHECK(parse_key("]") == key::kRBracket);
    CHECK(parse_key("-") == key::kMinus);
    CHECK(parse_key("=") == key::kEquals);
    CHECK(parse_key("q") == 'Q');
    CHECK(parse_key("7") == '7');
    CHECK(parse_key("F1") == 0x70);
    CHECK(parse_key("f24") == 0x87);
    CHECK_FALSE(parse_key("F25"));
    CHECK_FALSE(parse_key("F0"));
    CHECK_FALSE(parse_key("F01"));
    CHECK_FALSE(parse_key(""));
    CHECK_FALSE(parse_key("LB"));
    CHECK_FALSE(parse_key("!"));
    for (const char* n : {"[", "]", "-", "=", "\\", "'", ",", ".", "/", "`", "A", "Z", "0", "9", "F1", "F12", "F24"})
        CHECK(key_name(*parse_key(n)) == n);
    CHECK(key_name(0) == "?");
}

TEST_CASE("a key press shifts once in manual while driving") {
    KeyboardInput k;
    CHECK(k.update(up(), kManual).shift == 1);
    CHECK(k.update(up(), kManual).shift == 0);  // still held: no repeat
    CHECK(k.update({}, kManual).shift == 0);
    CHECK(k.update(down(), kManual).shift == -1);
    CHECK(k.update({}, kManual).shift == 0);
    CHECK(k.update(up(), kManual).shift == 1);
}

TEST_CASE("shift keys do nothing in automatic or out of the car") {
    KeyboardInput k;
    CHECK(k.update(up(), kAuto).shift == 0);
    CHECK(k.update({}, kAuto).shift == 0);
    CHECK(k.update(down(), kOnFoot).shift == 0);
    // Held through switching to manual: nothing until pressed again.
    CHECK(k.update(down(), kManual).shift == 0);
    CHECK(k.update({}, kManual).shift == 0);
    CHECK(k.update(down(), kManual).shift == -1);
}

TEST_CASE("the toggle key switches manual/auto once per press, while driving") {
    KeyboardInput k;
    CHECK(k.update(toggle(), kAuto).toggled);
    CHECK_FALSE(k.update(toggle(), kManual).toggled);  // held
    CHECK_FALSE(k.update({}, kManual).toggled);
    CHECK_FALSE(k.update(toggle(), kOnFoot).toggled);
    CHECK_FALSE(k.update({}, kParked).toggled);
    CHECK_FALSE(k.update(toggle(), kParked).toggled);
}

TEST_CASE("the clutch is in while its key is held, in manual, in a car") {
    KeyboardInput k;
    CHECK(k.update(clutch(), kManual).clutch);
    CHECK(k.update(clutch(), kManual).clutch);
    CHECK(k.update(clutch(), kParked).clutch);  // in a car, gearbox not found yet
    CHECK_FALSE(k.update(clutch(), kAuto).clutch);
    CHECK_FALSE(k.update(clutch(), kOnFoot).clutch);
    CHECK_FALSE(k.update({}, kManual).clutch);
}

TEST_CASE("clutch held while shifting: both") {
    KeyboardInput k;
    const auto o = k.update({true, false, true, false}, kManual);
    CHECK(o.shift == 1);
    CHECK(o.clutch);
}

TEST_CASE("ini: auto input with [ ] - = 0 by default") {
    const auto r = parse_config("");
    CHECK(r.config.input == InputMode::Auto);
    CHECK(r.config.keys.up == key::kLBracket);
    CHECK(r.config.keys.down == key::kRBracket);
    CHECK(r.config.keys.clutch == key::kMinus);
    CHECK(r.config.keys.toggle == key::kEquals);
    CHECK(r.config.keys.gauge == key::k0);
}

TEST_CASE("ini: input mode and keys") {
    const auto r = parse_config("input = Gamepad\nkey_up = e\nkey_down = q\nkey_clutch = off\nkey_toggle = =\n");
    CHECK(r.warnings.empty());
    CHECK(r.config.input == InputMode::Gamepad);
    CHECK(r.config.keys.up == 'E');
    CHECK(r.config.keys.down == 'Q');
    CHECK(r.config.keys.clutch == 0);
    CHECK(r.config.keys.toggle == key::kEquals);
    CHECK(r.config.keys.gauge == key::k0);

    const auto bad = parse_config("input = mouse\nkey_up = off\nkey_down = LB\n");
    CHECK(bad.warnings.size() == 3);
    CHECK(bad.config.input == InputMode::Auto);
    CHECK(bad.config.keys.up == key::kLBracket);
    CHECK(bad.config.keys.down == key::kRBracket);
}

TEST_CASE("ini: keys that share a key fall back to [ ] - = 0") {
    for (const char* text : {"key_up = ]\n", "key_clutch = [\n", "key_toggle = -\n", "key_gauge = =\n"}) {
        const auto r = parse_config(text);
        CHECK(r.warnings.size() == 1);
        CHECK(r.config.keys.up == key::kLBracket);
        CHECK(r.config.keys.down == key::kRBracket);
        CHECK(r.config.keys.clutch == key::kMinus);
        CHECK(r.config.keys.toggle == key::kEquals);
    }
    CHECK(parse_config("key_clutch = off\nkey_toggle = off\nkey_gauge = off\n").warnings.empty());
    CHECK(parse_config("key_gauge = F5\n").config.keys.gauge == 0x74);
}

TEST_CASE("the gauge key shows/hides the gauge once per press, whenever the player sits in a car") {
    KeyboardInput k;
    CHECK(k.update(gauge(), kInCarGauge).gauge_toggled);        // no hold-DOWN needed, any mode
    CHECK_FALSE(k.update(gauge(), kInCarGauge).gauge_toggled);  // held
    CHECK_FALSE(k.update({}, kInCarGauge).gauge_toggled);
    CHECK(k.update(gauge(), kManual).gauge_toggled == false);  // kManual: no gauge registered
    CHECK_FALSE(k.update({}, kOnFootGauge).gauge_toggled);
    CHECK_FALSE(k.update(gauge(), kOnFootGauge).gauge_toggled);
    CHECK_FALSE(k.update({}, kNoGauge).gauge_toggled);
    CHECK_FALSE(k.update(gauge(), kNoGauge).gauge_toggled);
}

TEST_CASE("holding key_down in manual mode engages Park once per hold and phone_open pauses keyboard bindings") {
    KeyboardInput k;
    CHECK_FALSE(k.update(down(), kManual, 1000).park);
    CHECK_FALSE(k.update(down(), kManual, 1000 + shift_timing::kParkHoldMs - 1).park);
    CHECK(k.update(down(), kManual, 1000 + shift_timing::kParkHoldMs).park);
    CHECK_FALSE(k.update(down(), kManual, 1000 + shift_timing::kParkHoldMs + 200).park);
    CHECK_FALSE(k.update({}, kManual, 3000).park);

    // While the in-game phone is open, keyboard bindings do not shift, clutch, toggle, or cycle HUD.
    const ShiftContext phone{true, true, true, true, false, true};
    const auto o = k.update({true, false, true, true, true}, phone, 4000);
    CHECK(o.shift == 0);
    CHECK_FALSE(o.clutch);
    CHECK_FALSE(o.toggled);
    CHECK_FALSE(o.gauge_toggled);
    // Keys still held when phone closes do not fire phantom edges until released and pressed again.
    CHECK(k.update({true, false, false, true, true}, kManual, 4100).shift == 0);
    CHECK(k.update({}, kManual, 4200).shift == 0);
    CHECK(k.update(up(), kManual, 4300).shift == 1);
}

TEST_CASE("mouse buttons and named navigation/numpad keys parse and round-trip cleanly") {
    CHECK(parse_key("Mouse4") == key::kMouse4);
    CHECK(parse_key("mouse5") == key::kMouse5);
    CHECK(parse_key("MB4") == key::kMouse4);
    CHECK(parse_key("xbutton2") == key::kMouse5);
    CHECK(parse_key("Mouse3") == key::kMouse3);
    CHECK(parse_key("PgUp") == key::kPgUp);
    CHECK(parse_key("PageDown") == key::kPgDn);
    CHECK(parse_key("Num+") == key::kNumAdd);
    CHECK(parse_key("Num-") == key::kNumSub);
    CHECK(parse_key("Up") == key::kUp);
    CHECK(parse_key("Num9") == 0x69);

    for (const char* n : {"Mouse3", "Mouse4", "Mouse5", "PgUp", "PgDn", "Num+",  "Num-", "Up",   "Down", "Left",
                          "Right",  "Home",   "End",    "Ins",  "Del",  "Shift", "Tab",  "Back", "Num0", "Num9"}) {
        const auto vk = parse_key(n);
        REQUIRE(vk.has_value());
        CHECK(key_name(*vk) == n);
    }

    const auto cfg = parse_config("key_up = Mouse5\nkey_down = Mouse4\nkey_park = P\n");
    CHECK(cfg.warnings.empty());
    CHECK(cfg.config.keys.up == key::kMouse5);
    CHECK(cfg.config.keys.down == key::kMouse4);
    CHECK(cfg.config.keys.park == key::kP);
}

TEST_CASE("dedicated key_park defaults to P, fires park_toggle once per press, and checks clashes") {
    const auto def = parse_config("");
    CHECK(def.config.keys.park == key::kP);
    CHECK(parse_config("key_park = off\n").config.keys.park == 0u);
    CHECK(parse_config("key_park = [\n").warnings.size() == 1u);

    KeyboardInput k;
    KeysDown park_down{};
    park_down.park = true;
    CHECK(k.update(park_down, kManual, 100).park_toggle);
    CHECK_FALSE(k.update(park_down, kManual, 150).park_toggle);
    CHECK_FALSE(k.update({}, kManual, 200).park_toggle);
    CHECK_FALSE(k.update(park_down, kAuto, 250).park_toggle);
    CHECK_FALSE(k.update({}, kAuto, 300).park_toggle);
    CHECK(k.update(park_down, kManual, 350).park_toggle);

    SharedState s;
    s.manual.store(true);
    s.drive_mode.store(static_cast<std::uint8_t>(DriveMode::Manual));
    s.park_req.store(true);
    s.step_pre_drive_shift(0.0f);
    CHECK(s.parked.load());
    s.unpark_req.store(true);
    s.step_pre_drive_shift(0.0f);
    CHECK_FALSE(s.parked.load());
    CHECK(s.gear.load() == 1);
}

TEST_CASE("SoftThrottleState caps single W press and unlocks 100% on double-tap W") {
    SoftThrottleState st;
    CHECK(st.step(false, true, 0.45f, 100) == doctest::Approx(1.0f));
    // First W hold: capped at soft_cap.
    CHECK(st.step(true, true, 0.45f, 1000) == doctest::Approx(0.45f));
    CHECK(st.step(true, true, 0.45f, 1100) == doctest::Approx(0.45f));
    // Release and re-press within kThrottleDoubleTapMs -> 100% full throttle.
    CHECK(st.step(true, false, 0.45f, 1150) == doctest::Approx(1.0f));
    CHECK(st.step(true, true, 0.45f, 1250) == doctest::Approx(1.0f));
    CHECK(st.step(true, true, 0.45f, 2000) == doctest::Approx(1.0f));
    // Releasing from full throttle resets cleanly so the next single press is soft again.
    CHECK(st.step(true, false, 0.45f, 2050) == doctest::Approx(1.0f));
    CHECK(st.step(true, true, 0.45f, 2150) == doctest::Approx(0.45f));
    // Cruising on single W for several seconds, then quickly lifting and re-pressing W kicks down to 100%.
    CHECK(st.step(true, true, 0.45f, 5000) == doctest::Approx(0.45f));
    CHECK(st.step(true, false, 0.45f, 5100) == doctest::Approx(1.0f));
    CHECK(st.step(true, true, 0.45f, 5100 + kThrottleRepressMs) == doctest::Approx(1.0f));
    // Releasing from full throttle and waiting longer than kThrottleRepressMs starts soft again.
    CHECK(st.step(true, false, 0.45f, 6000) == doctest::Approx(1.0f));
    CHECK(st.step(true, true, 0.45f, 6000 + kThrottleRepressMs + 100) == doctest::Approx(0.45f));
    // Lifting from soft cruise and pausing longer than kThrottleRepressMs stays soft on re-press.
    CHECK(st.step(true, false, 0.45f, 7000) == doctest::Approx(1.0f));
    CHECK(st.step(true, true, 0.45f, 7000 + kThrottleRepressMs + 50) == doctest::Approx(0.45f));
}

TEST_CASE("PlaneThrottleHold toggles, steps +/-10%, and cancels on double-tap throttle or brake") {
    PlaneThrottleHold ph;
    // Disabled or not in plane stays off.
    CHECK_FALSE(ph.step(false, true, true, 0, 0.50f, false, false, 100).active);
    CHECK_FALSE(ph.step(true, false, true, 0, 0.50f, false, false, 100).active);

    // Toggle engages at configured preset (50%).
    auto o = ph.step(true, true, true, 0, 0.50f, false, false, 1000);
    CHECK(o.active);
    CHECK(o.throttle_floor == doctest::Approx(0.50f));

    // Step up/down moves +/-10%.
    o = ph.step(true, true, false, 1, 0.50f, false, false, 1100);
    CHECK(o.active);
    CHECK(o.throttle_floor == doctest::Approx(0.60f));
    o = ph.step(true, true, false, -3, 0.50f, false, false, 1200);
    CHECK(o.active);
    CHECK(o.throttle_floor == doctest::Approx(0.30f));

    // Single throttle tap keeps hold active; double-tap within window cancels back to manual.
    o = ph.step(true, true, false, 0, 0.50f, true, false, 1300);
    CHECK(o.active);
    o = ph.step(true, true, false, 0, 0.50f, false, false, 1380);
    CHECK(o.active);
    o = ph.step(true, true, false, 0, 0.50f, true, false, 1500);
    CHECK_FALSE(o.active);
    CHECK(o.throttle_floor == doctest::Approx(0.0f));

    // Re-engage via step up and verify brake cancels immediately.
    o = ph.step(true, true, false, 1, 0.40f, false, false, 2000);
    CHECK(o.active);
    CHECK(o.throttle_floor == doctest::Approx(0.40f));
    o = ph.step(true, true, false, 0, 0.40f, false, true, 2100);
    CHECK_FALSE(o.active);

    // Stepping below 20% turns hold off.
    o = ph.step(true, true, true, 0, 0.20f, false, false, 2500);
    CHECK(o.active);
    o = ph.step(true, true, false, -1, 0.20f, false, false, 2600);
    CHECK_FALSE(o.active);
}
