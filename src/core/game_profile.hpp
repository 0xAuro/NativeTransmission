// Build-keyed GameProfile table wrapping RVAs, gearbox offsets, and hook prologues.
// Pure C++20: mirrors vise_target_image_info_v1 metadata without including <vise.h>.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include "core/game_facts.hpp"

namespace mt {

struct GameProfile {
    std::string_view build_id;
    std::uint64_t expected_image_size = 0;  // 0 = wildcard when matching by build_id alone
    std::uint32_t expected_timestamp = 0;   // 0 = wildcard when matching by build_id alone

    // Core inline hook RVAs
    std::uint64_t gearbox_update_rva = 0;
    std::uint64_t pad_set_button_rva = 0;
    std::uint64_t pad_set_trigger_rva = 0;

    // Gearbox field offsets
    std::uint32_t gb_ratios = 0;
    std::uint32_t gb_drive_state = 0;
    std::uint32_t gb_clutch_now = 0;
    std::uint32_t gb_clutch_target = 0;
    std::uint32_t gb_final_drive = 0;
    std::uint32_t gb_engaged = 0;
    std::uint32_t gb_wanted = 0;
    std::uint32_t gb_count = 0;
    std::uint32_t gb_highest = 0;
    std::uint32_t gb_lowest = 0;
    std::uint32_t gb_reverse = 0;
    std::uint32_t gb_first = 0;

    // ECS accessors & telemetry globals
    std::uint64_t ecs_vehicle_resolve_rva = 0;
    std::uint64_t ecs_electric_check_rva = 0;
    std::uint64_t ecs_trans_comp_rva = 0;
    std::uint64_t ecs_engine_comp_rva = 0;
    std::uint64_t ecs_control_comp_rva = 0;
    std::uint64_t ecs_pedal_write_rva = 0;
    std::uint64_t ecs_audio_comp_rva = 0;
    std::uint64_t ecs_audio_voice_find_rva = 0;
    std::uint64_t ecs_exhaust_event_rva = 0;
    std::uint64_t ecs_outside_temp_rva = 0;
    std::uint64_t ecs_voltage_run_rva = 0;
    std::uint64_t ecs_voltage_off_rva = 0;

    // Mid-function hook sites
    std::uint64_t mid_audio_rpm_rva = 0;
    std::uint64_t mid_audio_mix_rva = 0;
    std::uint64_t mid_wheel_read_rva = 0;
    std::uint64_t mid_wheel_brake_rva = 0;
    std::uint64_t mid_dashboard_rva = 0;
    std::uint64_t prompt_mgr_global_rva = 0;
    std::uint64_t register_prompt_rva = 0;
};

inline constexpr GameProfile kProfile1021{
    .build_id = game::kSupportedBuild,
    .expected_image_size = 0,
    .expected_timestamp = 0,
    .gearbox_update_rva = game::kGearboxUpdateRva,
    .pad_set_button_rva = game::kPadSetButtonRva,
    .pad_set_trigger_rva = game::kPadSetTriggerRva,
    .gb_ratios = game::gearbox::kRatios,
    .gb_drive_state = game::gearbox::kDriveState,
    .gb_clutch_now = game::gearbox::kClutchNow,
    .gb_clutch_target = game::gearbox::kClutchTarget,
    .gb_final_drive = game::gearbox::kFinalDrive,
    .gb_engaged = game::gearbox::kEngaged,
    .gb_wanted = game::gearbox::kWanted,
    .gb_count = game::gearbox::kCount,
    .gb_highest = game::gearbox::kHighest,
    .gb_lowest = game::gearbox::kLowest,
    .gb_reverse = game::gearbox::kReverse,
    .gb_first = game::gearbox::kFirst,
    .ecs_vehicle_resolve_rva = game::ecs::kVehicleResolveRva,
    .ecs_electric_check_rva = game::ecs::kElectricCheckRva,
    .ecs_trans_comp_rva = game::ecs::kTransCompRva,
    .ecs_engine_comp_rva = game::ecs::kEngineCompRva,
    .ecs_control_comp_rva = game::ecs::kControlCompRva,
    .ecs_pedal_write_rva = game::ecs::kPedalWriteRva,
    .ecs_audio_comp_rva = game::ecs::kAudioCompRva,
    .ecs_audio_voice_find_rva = game::ecs::kAudioVoiceFindRva,
    .ecs_exhaust_event_rva = game::ecs::kExhaustEventRva,
    .ecs_outside_temp_rva = game::ecs::kOutsideTempRva,
    .ecs_voltage_run_rva = game::ecs::kVoltageRunRva,
    .ecs_voltage_off_rva = game::ecs::kVoltageOffRva,
    .mid_audio_rpm_rva = game::ecs::kAudioRpmMidRva,
    .mid_audio_mix_rva = game::ecs::kAudioMixMidRva,
    .mid_wheel_read_rva = game::ecs::kWheelReadMidRva,
    .mid_wheel_brake_rva = game::ecs::kWheelBrakeMidRva,
    .mid_dashboard_rva = game::ecs::kDashboardMidRva,
    .prompt_mgr_global_rva = game::kPromptMgrGlobalRva,
    .register_prompt_rva = game::kRegisterPromptRva,
};

inline constexpr std::array<GameProfile, 1> kGameProfiles{kProfile1021};

// Mirrors vise_target_image_info_v1 build/image fields without coupling core to <vise.h>.
struct TargetImageKey {
    std::string_view build_id;
    std::uint64_t image_size = 0;
    std::uint32_t timestamp = 0;
};

[[nodiscard]] constexpr const GameProfile* find_game_profile(const TargetImageKey& key) noexcept {
    for (const auto& p : kGameProfiles) {
        if (!key.build_id.empty() && key.build_id != p.build_id) continue;
        if (p.expected_image_size != 0 && key.image_size != 0 && key.image_size != p.expected_image_size) continue;
        if (p.expected_timestamp != 0 && key.timestamp != 0 && key.timestamp != p.expected_timestamp) continue;
        if (key.build_id.empty() && p.expected_image_size == 0 && p.expected_timestamp == 0) continue;
        return &p;
    }
    return nullptr;
}

}  // namespace mt
