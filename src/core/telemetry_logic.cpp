#include "core/telemetry_logic.hpp"

namespace mt {
namespace {
constexpr float kGravity = 9.80665f;
constexpr float kRadToDeg = 57.2957795f;
constexpr float kMph60 = 26.8224f;
constexpr float kMph100 = 44.7040f;
constexpr float kMph130 = 58.1152f;
constexpr float kQuarterMileM = 402.336f;
}  // namespace

void KinematicsTracker::update(float local_vx, float local_vy, float dt_sec, bool has_fwd, float fwd_x, float fwd_y) {
    if (!std::isfinite(local_vx) || !std::isfinite(local_vy) || !std::isfinite(dt_sec)) return;
    const float dt = std::clamp(dt_sec, 0.001f, 0.2f);
    const bool fwd_ok = has_fwd && std::isfinite(fwd_x) && std::isfinite(fwd_y) && std::hypot(fwd_x, fwd_y) > 0.1f;
    float yaw_rate_cw = 0.0f;
    if (fwd_ok && has_prev_fwd) {
        // RAGE world XY (+X east, +Y north): clockwise (right) turn yields negative 2D cross product.
        const float cross = prev_fwd_x * fwd_y - prev_fwd_y * fwd_x;
        const float dot = prev_fwd_x * fwd_x + prev_fwd_y * fwd_y;
        const float d_yaw_cw = -std::atan2(cross, dot);
        yaw_rate_cw = std::clamp(d_yaw_cw / dt, -8.0f, 8.0f);
    }
    if (has_prev) {
        // Body-frame acceleration with centripetal term: a_lat = dv_x/dt + omega * v_y, a_lon = dv_y/dt - omega * v_x.
        const float raw_lat = ((local_vx - prev_vx) / dt + yaw_rate_cw * local_vy) / kGravity;
        const float raw_lon = ((local_vy - prev_vy) / dt - yaw_rate_cw * local_vx) / kGravity;
        const float clamped_lat = std::clamp(raw_lat, -12.0f, 12.0f);
        const float clamped_lon = std::clamp(raw_lon, -12.0f, 12.0f);
        const float alpha = std::min(1.0f, dt * 14.0f);
        g_lat += (clamped_lat - g_lat) * alpha;
        g_lon += (clamped_lon - g_lon) * alpha;
    }
    prev_vx = local_vx;
    prev_vy = local_vy;
    has_prev = true;
    if (fwd_ok) {
        prev_fwd_x = fwd_x;
        prev_fwd_y = fwd_y;
        has_prev_fwd = true;
    } else {
        has_prev_fwd = false;
    }

    const float speed = std::hypot(local_vx, local_vy);
    if (speed >= 2.5f && local_vy > 0.8f) {
        drift_angle_deg = std::atan2(local_vx, local_vy) * kRadToDeg;
        if (std::fabs(drift_angle_deg) >= 8.0f) {
            drift_timer_sec += dt;
            drift_grace_sec = 0.65f;
        } else if (drift_grace_sec > 0.0f) {
            drift_grace_sec = std::max(0.0f, drift_grace_sec - dt);
            if (drift_grace_sec <= 0.0f) drift_timer_sec = 0.0f;
        } else {
            drift_timer_sec = 0.0f;
        }
    } else {
        drift_angle_deg = 0.0f;
        drift_timer_sec = 0.0f;
        drift_grace_sec = 0.0f;
    }
}

void BoostTracker::update(bool fitted, float raw_signal, float load_pct, float dt_sec) {
    if (!fitted) {
        psi = 0.0f;
        return;
    }
    if (!std::isfinite(raw_signal) || !std::isfinite(load_pct) || !std::isfinite(dt_sec)) return;
    const float dt = std::clamp(dt_sec, 0.001f, 0.2f);
    // Map 0..1 turbo signal (-8 inHg vacuum at 0 -> +22 PSI at 1.0), modulated by load
    const float clamped = std::clamp(raw_signal, 0.0f, 1.2f);
    const float load_factor = std::clamp(load_pct / 100.0f, 0.0f, 1.0f);
    const float target = (clamped > 0.05f) ? (-4.0f + clamped * 24.0f) : (-8.0f + load_factor * 6.0f);
    psi += (target - psi) * std::min(1.0f, dt * 12.0f);
    peak_psi = std::max(peak_psi, psi);
}

namespace {

void step_drag_run(DragTimerState& st, float speed_ms, float dt) noexcept {
    st.elapsed_sec += dt;
    st.distance_m += speed_ms * dt;
    if (st.t_0_60 == 0.0f && speed_ms >= kMph60) {
        st.t_0_60 = st.elapsed_sec;
        st.t_60_mark = st.elapsed_sec;
    }
    if (st.t_0_100 == 0.0f && speed_ms >= kMph100) st.t_0_100 = st.elapsed_sec;
    if (st.t_60_mark > 0.0f && st.t_60_130 == 0.0f && speed_ms >= kMph130) {
        st.t_60_130 = st.elapsed_sec - st.t_60_mark;
    }
    if (st.t_qmile == 0.0f && st.distance_m >= kQuarterMileM) {
        st.t_qmile = st.elapsed_sec;
        st.qmile_trap_ms = speed_ms;
        st.running = false;
    }
    if (st.elapsed_sec > 35.0f) st.running = false;
}

void step_braking_run(DragTimerState& st, float speed_ms, float raw_rt, float raw_lt, float dt) noexcept {
    if (!st.braking_run) {
        if (speed_ms >= kMph60 && raw_lt >= 0.45f && raw_rt < 0.10f) {
            st.braking_run = true;
            st.brake_dist_m = 0.0f;
        }
        return;
    }
    if (raw_rt >= 0.20f) {
        st.braking_run = false;
        st.brake_dist_m = 0.0f;
    } else {
        st.brake_dist_m += speed_ms * dt;
    }
}

}  // namespace

void DragTimerState::update(float speed_ms, float raw_rt, float raw_lt, float dt_sec) {
    if (!std::isfinite(speed_ms) || !std::isfinite(raw_rt) || !std::isfinite(raw_lt) || !std::isfinite(dt_sec)) return;
    const float dt = std::clamp(dt_sec, 0.001f, 0.2f);

    if (speed_ms <= 0.35f) {
        armed = true;
        running = false;
        elapsed_sec = 0.0f;
        distance_m = 0.0f;
        t_60_mark = 0.0f;
        if (braking_run) {
            last_brake_m = brake_dist_m;
            braking_run = false;
            brake_dist_m = 0.0f;
        }
        return;
    }

    if (armed && !running && speed_ms > 0.5f && raw_rt >= 0.25f) {
        armed = false;
        running = true;
        elapsed_sec = 0.0f;
        distance_m = 0.0f;
        t_0_60 = 0.0f;
        t_0_100 = 0.0f;
        t_60_130 = 0.0f;
        t_60_mark = 0.0f;
        t_qmile = 0.0f;
        qmile_trap_ms = 0.0f;
    }

    if (running) step_drag_run(*this, speed_ms, dt);
    step_braking_run(*this, speed_ms, raw_rt, raw_lt, dt);
}

}  // namespace mt
