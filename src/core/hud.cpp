#include "core/hud.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace mt {

DialScale dial_scale(float limiter_rpm) {
    DialScale d;
    if (!std::isfinite(limiter_rpm) || limiter_rpm <= 0.0f) return d;
    // Allow 12% headroom above nominal top_rpm (at least +500 RPM) so high-revving
    // cars that overshoot nominal redline in stock/auto stay cleanly inside the dial
    // (e.g. an 8500 RPM supercar gets a 10k dial matching its first-person dashboard).
    const float ceiling = std::max(limiter_rpm + 500.0f, limiter_rpm * 1.12f);
    const float k = std::clamp(std::ceil(ceiling / 1000.0f), 3.0f, 12.0f);
    d.top_k = static_cast<std::int32_t>(k);
    d.red_from = std::clamp(limiter_rpm * kRedZoneShare / 1000.0f / k, 0.3f, 1.0f);
    return d;
}

float dial_angle_deg(float share) {
    if (!std::isfinite(share)) share = 0.0f;
    return kDialStartDeg + kDialSweepDeg * std::clamp(share, -0.02f, 1.04f);
}

GaugeBox gauge_box(float vw, float vh, float size, float x_pct, float y_pct) {
    GaugeBox b;
    if (!std::isfinite(vw) || vw <= 0.0f || !std::isfinite(vh) || vh <= 0.0f || !std::isfinite(size) || size <= 0.0f) {
        return b;
    }
    if (!std::isfinite(x_pct)) x_pct = 0.0f;
    if (!std::isfinite(y_pct)) y_pct = 100.0f;
    b.unit = size * vh / 1080.0f;
    const float w = kGaugeBoxW * b.unit;
    const float h = kGaugeBoxH * b.unit;
    b.left = std::clamp(x_pct * 0.01f * vw, 0.0f, std::max(0.0f, vw - w));
    b.top = std::clamp(y_pct * 0.01f * vh - h, 0.0f, std::max(0.0f, vh - h));
    return b;
}

PromptRow prompt_row(float vw, float vh, float x_pct, float y_pct) {
    PromptRow r;
    if (!(vw > 0.0f && vh > 0.0f && std::isfinite(vw) && std::isfinite(vh))) return r;
    if (!std::isfinite(x_pct)) x_pct = 100.0f;
    if (!std::isfinite(y_pct)) y_pct = 50.0f;
    r.px = vh / 1080.0f;
    const float half = kPromptCircle * 0.5f * r.px;
    r.right = std::clamp(x_pct * 0.01f * vw, std::min(vw, 2.0f * half), vw);
    r.centre = std::clamp(y_pct * 0.01f * vh - kPromptPitch * r.px, std::min(vh, half), std::max(half, vh - half));
    return r;
}

float ease_toward(float shown, float target, float dt_seconds, float rate) {
    if (!std::isfinite(target)) return shown;
    if (!std::isfinite(shown) || !(rate > 0.0f)) return target;
    if (!(dt_seconds > 0.0f)) return shown;
    if (dt_seconds > 1.0f) return target;  // a long gap (paused, reloaded): jump
    return shown + (target - shown) * (1.0f - std::exp(-dt_seconds * rate));
}

std::string_view gear_label(std::int32_t driver_gear) {
    static constexpr std::array<std::string_view, 20> kForward = {
        "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16", "17", "18", "19", "20"};
    if (driver_gear == kDriverGearPark) return "P";
    if (driver_gear == -1) return "R";
    if (driver_gear == 0) return "N";
    if (driver_gear >= 1 && std::cmp_less_equal(driver_gear, kForward.size()))
        return kForward[static_cast<std::size_t>(driver_gear - 1)];
    return "?";
}

}  // namespace mt
