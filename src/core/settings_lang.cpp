#include "core/settings_lang.hpp"

#include <array>

namespace mt {
namespace {

struct PauseRowIdMapping {
    PauseRow pause_row;
    LocalizedRowId row_id;
};

constexpr std::array<PauseRowIdMapping, kLocalizedRowCount> kPauseRowIdMap = {{
    {PauseRow::StartManual, LocalizedRowId::StartManual},
    {PauseRow::RealAutoMode, LocalizedRowId::RealAutoMode},
    {PauseRow::StartGear, LocalizedRowId::StartGear},
    {PauseRow::AutoParkServiceMenu, LocalizedRowId::AutoParkServiceMenu},
    {PauseRow::RequireClutchToShift, LocalizedRowId::RequireClutchToShift},
    {PauseRow::ClutchBite, LocalizedRowId::ClutchBite},
    {PauseRow::RevRetention, LocalizedRowId::RevRetention},
    {PauseRow::OverRevLimit, LocalizedRowId::OverRevLimit},
    {PauseRow::AutoDownshiftFirst, LocalizedRowId::AutoDownshiftFirst},
    {PauseRow::ReverseLockoutMoving, LocalizedRowId::ReverseLockoutMoving},
    {PauseRow::AutoSportMode, LocalizedRowId::AutoSportMode},
    {PauseRow::AutoFastShifts, LocalizedRowId::AutoFastShifts},
    {PauseRow::AutoHoldGear, LocalizedRowId::AutoHoldGear},
    {PauseRow::AutoTempManual, LocalizedRowId::AutoTempManual},
    {PauseRow::ShiftThrottleCut, LocalizedRowId::ShiftThrottleCut},
    {PauseRow::ShiftThrottleCutMs, LocalizedRowId::ShiftThrottleCutMs},
    {PauseRow::FastManualShifts, LocalizedRowId::FastManualShifts},
    {PauseRow::IdleCreep, LocalizedRowId::IdleCreep},
    {PauseRow::CreepStrength, LocalizedRowId::CreepStrength},
    {PauseRow::EngineBraking, LocalizedRowId::EngineBraking},
    {PauseRow::EngineBrakingInAutoD, LocalizedRowId::EngineBrakingInAutoD},
    {PauseRow::AutoBrakeLights, LocalizedRowId::AutoBrakeLights},

    {PauseRow::TyreHeat, LocalizedRowId::TyreHeat},
    {PauseRow::BrakeHeatFade, LocalizedRowId::BrakeHeatFade},
    {PauseRow::BrakeFadeFeedback, LocalizedRowId::BrakeFadeFeedback},
    {PauseRow::RearWheelSteering, LocalizedRowId::RearWheelSteering},
    {PauseRow::LaunchControl, LocalizedRowId::LaunchControl},
    {PauseRow::LaunchTriggerRow, LocalizedRowId::LaunchTriggerRow},
    {PauseRow::LaunchRpmPct, LocalizedRowId::LaunchRpmPct},
    {PauseRow::LaunchTurboSpool, LocalizedRowId::LaunchTurboSpool},
    {PauseRow::RevLimiter, LocalizedRowId::RevLimiter},
    {PauseRow::FreeRevAudio, LocalizedRowId::FreeRevAudio},

    {PauseRow::ExhaustVolumeBoost, LocalizedRowId::ExhaustVolumeBoost},
    {PauseRow::ExhaustOpenValvesManual, LocalizedRowId::ExhaustOpenValvesManual},
    {PauseRow::ExhaustDynamics, LocalizedRowId::ExhaustDynamics},
    {PauseRow::ExhaustOnStock, LocalizedRowId::ExhaustOnStock},
    {PauseRow::ExhaustPops, LocalizedRowId::ExhaustPops},
    {PauseRow::ExhaustPopMin, LocalizedRowId::ExhaustPopMin},
    {PauseRow::ExhaustPopMax, LocalizedRowId::ExhaustPopMax},
    {PauseRow::ExhaustPopIntervalMs, LocalizedRowId::ExhaustPopIntervalMs},
    {PauseRow::ExhaustPopIntervalRandom, LocalizedRowId::ExhaustPopIntervalRandom},
    {PauseRow::ExhaustPopIntervalMinMs, LocalizedRowId::ExhaustPopIntervalMinMs},
    {PauseRow::ExhaustPopIntervalMaxMs, LocalizedRowId::ExhaustPopIntervalMaxMs},
    {PauseRow::ExhaustPopMinRpm, LocalizedRowId::ExhaustPopMinRpm},
    {PauseRow::ExhaustPopChance, LocalizedRowId::ExhaustPopChance},
    {PauseRow::OverrunBurble, LocalizedRowId::OverrunBurble},
    {PauseRow::BurbleMaxPops, LocalizedRowId::BurbleMaxPops},
    {PauseRow::BurbleIntensity, LocalizedRowId::BurbleIntensity},
    {PauseRow::BurbleDurationMs, LocalizedRowId::BurbleDurationMs},
    {PauseRow::BurbleMinRpmPct, LocalizedRowId::BurbleMinRpmPct},
    {PauseRow::BurbleMinSpeedMph, LocalizedRowId::BurbleMinSpeedMph},
    {PauseRow::ExhaustFlames, LocalizedRowId::ExhaustFlames},
    {PauseRow::ExhaustFlameScale, LocalizedRowId::ExhaustFlameScale},
    {PauseRow::ExhaustFlameIntervalMs, LocalizedRowId::ExhaustFlameIntervalMs},
    {PauseRow::ExhaustSmoke, LocalizedRowId::ExhaustSmoke},

    {PauseRow::TcsMode, LocalizedRowId::TcsMode},
    {PauseRow::EscMode, LocalizedRowId::EscMode},
    {PauseRow::AbsMode, LocalizedRowId::AbsMode},
    {PauseRow::DriftAssist, LocalizedRowId::DriftAssist},
    {PauseRow::TriggerGripFeedback, LocalizedRowId::TriggerGripFeedback},
    {PauseRow::RevLimiterVibration, LocalizedRowId::RevLimiterVibration},
    {PauseRow::PowerSlideProtection, LocalizedRowId::PowerSlideProtection},
    {PauseRow::AutoClutchArmed, LocalizedRowId::AutoClutchArmed},
    {PauseRow::AutoSwitchWeaponManual, LocalizedRowId::AutoSwitchWeaponManual},
    {PauseRow::AutoSwitchPhoneManual, LocalizedRowId::AutoSwitchPhoneManual},
    {PauseRow::StallEngine, LocalizedRowId::StallEngine},
    {PauseRow::EngineDamage, LocalizedRowId::EngineDamage},
    {PauseRow::EngineDamageScale, LocalizedRowId::EngineDamageScale},
    {PauseRow::TruckRangeSplitter, LocalizedRowId::TruckRangeSplitter},
    {PauseRow::JakeBrake, LocalizedRowId::JakeBrake},
    {PauseRow::PlaneThrottleHold, LocalizedRowId::PlaneThrottleHold},
    {PauseRow::PlaneThrottlePreset, LocalizedRowId::PlaneThrottlePreset},

    {PauseRow::SpeedUnit, LocalizedRowId::SpeedUnit},
    {PauseRow::HudStartMode, LocalizedRowId::HudStartMode},
    {PauseRow::HudThemeRow, LocalizedRowId::HudThemeRow},
    {PauseRow::HudAccentColorRow, LocalizedRowId::HudAccentColorRow},
    {PauseRow::HudNeedleColorRow, LocalizedRowId::HudNeedleColorRow},
    {PauseRow::HudTextColorRow, LocalizedRowId::HudTextColorRow},
    {PauseRow::HudFontRow, LocalizedRowId::HudFontRow},
    {PauseRow::HudStatusBadges, LocalizedRowId::HudStatusBadges},
    {PauseRow::HudBadgeStyleRow, LocalizedRowId::HudBadgeStyleRow},
    {PauseRow::HudBadgeColorRow, LocalizedRowId::HudBadgeColorRow},
    {PauseRow::HudSpeedometer, LocalizedRowId::HudSpeedometer},
    {PauseRow::HudSize, LocalizedRowId::HudSize},
    {PauseRow::HudWidgetScale, LocalizedRowId::HudWidgetScale},
    {PauseRow::HudPassengerMode, LocalizedRowId::HudPassengerMode},
    {PauseRow::HudBoostGauge, LocalizedRowId::HudBoostGauge},
    {PauseRow::HudFuelGauge, LocalizedRowId::HudFuelGauge},
    {PauseRow::HudFuelWarnPct, LocalizedRowId::HudFuelWarnPct},
    {PauseRow::HudEngineSensors, LocalizedRowId::HudEngineSensors},
    {PauseRow::TempUnitRow, LocalizedRowId::TempUnitRow},
    {PauseRow::PowerUnitRow, LocalizedRowId::PowerUnitRow},
    {PauseRow::HudShiftLight, LocalizedRowId::HudShiftLight},
    {PauseRow::HudPedalBars, LocalizedRowId::HudPedalBars},
    {PauseRow::HudGforceGlobe, LocalizedRowId::HudGforceGlobe},
    {PauseRow::HudDriftTelemetry, LocalizedRowId::HudDriftTelemetry},
    {PauseRow::HudDragTimers, LocalizedRowId::HudDragTimers},

    {PauseRow::InputModeRow, LocalizedRowId::InputModeRow},
    {PauseRow::PadShiftUp, LocalizedRowId::PadShiftUp},
    {PauseRow::PadShiftDown, LocalizedRowId::PadShiftDown},
    {PauseRow::PadClutch, LocalizedRowId::PadClutch},
    {PauseRow::PadHandsOff, LocalizedRowId::PadHandsOff},
    {PauseRow::PadGaugeToggle, LocalizedRowId::PadGaugeToggle},
    {PauseRow::PadHandsOffModeSwitch, LocalizedRowId::PadHandsOffModeSwitch},
    {PauseRow::KeyShiftUp, LocalizedRowId::KeyShiftUp},
    {PauseRow::KeyShiftDown, LocalizedRowId::KeyShiftDown},
    {PauseRow::KeyPark, LocalizedRowId::KeyPark},
    {PauseRow::KeyClutch, LocalizedRowId::KeyClutch},
    {PauseRow::KeyToggle, LocalizedRowId::KeyToggle},
    {PauseRow::KeyGauge, LocalizedRowId::KeyGauge},
    {PauseRow::KbSoftThrottle, LocalizedRowId::KbSoftThrottle},
    {PauseRow::KbSoftThrottleCap, LocalizedRowId::KbSoftThrottleCap},
    {PauseRow::PauseMenuEntry, LocalizedRowId::PauseMenuEntry},
    {PauseRow::CheckUpdates, LocalizedRowId::CheckUpdates},
    {PauseRow::WarnOutdatedVise, LocalizedRowId::WarnOutdatedVise},
    {PauseRow::DiagnosticLog, LocalizedRowId::DiagnosticLog},
    {PauseRow::Language, LocalizedRowId::Language},
}};

struct SectionMapping {
    PauseRow first_row;
    SettingsSection section;
};

constexpr std::array<SectionMapping, kNativeSectionCount> kSectionMap = {{
    {PauseRow::StartManual, SettingsSection::ModeAndStartup},
    {PauseRow::RequireClutchToShift, SettingsSection::ManualAndClutch},
    {PauseRow::AutoSportMode, SettingsSection::AutomaticAndSport},
    {PauseRow::ShiftThrottleCut, SettingsSection::ShiftAndCoastFeel},
    {PauseRow::TyreHeat, SettingsSection::ChassisAndBrakes},
    {PauseRow::LaunchControl, SettingsSection::LaunchControl},
    {PauseRow::RevLimiter, SettingsSection::RevLimiterAndEngine},
    {PauseRow::ExhaustVolumeBoost, SettingsSection::VolumeAndAcoustics},
    {PauseRow::ExhaustPops, SettingsSection::PopsAndBangs},
    {PauseRow::OverrunBurble, SettingsSection::OverrunBurble},
    {PauseRow::ExhaustFlames, SettingsSection::FlamesAndSmoke},
    {PauseRow::TcsMode, SettingsSection::TractionAndStability},
    {PauseRow::AutoClutchArmed, SettingsSection::CombatAndRealism},
    {PauseRow::TruckRangeSplitter, SettingsSection::HeavyTrucksAndUtility},
    {PauseRow::PlaneThrottleHold, SettingsSection::Aircraft},
    {PauseRow::SpeedUnit, SettingsSection::CoreGauge},
    {PauseRow::HudThemeRow, SettingsSection::Appearance},
    {PauseRow::HudStatusBadges, SettingsSection::StatusBadges},
    {PauseRow::HudBoostGauge, SettingsSection::Instruments},
    {PauseRow::HudShiftLight, SettingsSection::TelemetryAndTimers},
    {PauseRow::InputModeRow, SettingsSection::Controls},
    {PauseRow::KeyShiftUp, SettingsSection::KeyboardAndMouse},
    {PauseRow::PauseMenuEntry, SettingsSection::System},
    {PauseRow::Language, SettingsSection::Language},
}};

enum class WidgetRowKind : std::uint8_t { Mode, X, Y, Scale };

struct HudWidgetRowMap {
    PauseRow row;
    std::size_t widget_idx;
    WidgetRowKind kind;
};

constexpr std::array<HudWidgetRowMap, 51> kHudWidgetRows = {{
    {PauseRow::PosSpeedMode, 1u, WidgetRowKind::Mode},
    {PauseRow::PosSpeedX, 1u, WidgetRowKind::X},
    {PauseRow::PosSpeedY, 1u, WidgetRowKind::Y},
    {PauseRow::PosSpeedScale, 1u, WidgetRowKind::Scale},
    {PauseRow::PosSpeedUnitMode, 2u, WidgetRowKind::Mode},
    {PauseRow::PosSpeedUnitX, 2u, WidgetRowKind::X},
    {PauseRow::PosSpeedUnitY, 2u, WidgetRowKind::Y},
    {PauseRow::PosSpeedUnitScale, 2u, WidgetRowKind::Scale},
    {PauseRow::PosShiftLightMode, 3u, WidgetRowKind::Mode},
    {PauseRow::PosShiftLightX, 3u, WidgetRowKind::X},
    {PauseRow::PosShiftLightY, 3u, WidgetRowKind::Y},
    {PauseRow::PosShiftLightScale, 3u, WidgetRowKind::Scale},
    {PauseRow::PosPedalsMode, 4u, WidgetRowKind::Mode},
    {PauseRow::PosPedalsX, 4u, WidgetRowKind::X},
    {PauseRow::PosPedalsY, 4u, WidgetRowKind::Y},
    {PauseRow::PosPedalsScale, 4u, WidgetRowKind::Scale},
    {PauseRow::PosBadgesMode, 5u, WidgetRowKind::Mode},
    {PauseRow::PosBadgesX, 5u, WidgetRowKind::X},
    {PauseRow::PosBadgesY, 5u, WidgetRowKind::Y},
    {PauseRow::PosBadgesScale, 5u, WidgetRowKind::Scale},
    {PauseRow::PosTelemetryMode, 6u, WidgetRowKind::Mode},
    {PauseRow::PosTelemetryX, 6u, WidgetRowKind::X},
    {PauseRow::PosTelemetryY, 6u, WidgetRowKind::Y},
    {PauseRow::PosBoostMode, 7u, WidgetRowKind::Mode},
    {PauseRow::PosBoostX, 7u, WidgetRowKind::X},
    {PauseRow::PosBoostY, 7u, WidgetRowKind::Y},
    {PauseRow::PosBoostScale, 7u, WidgetRowKind::Scale},
    {PauseRow::PosFuelMode, 8u, WidgetRowKind::Mode},
    {PauseRow::PosFuelX, 8u, WidgetRowKind::X},
    {PauseRow::PosFuelY, 8u, WidgetRowKind::Y},
    {PauseRow::PosFuelScale, 8u, WidgetRowKind::Scale},
    {PauseRow::PosSensorsMode, 9u, WidgetRowKind::Mode},
    {PauseRow::PosSensorsX, 9u, WidgetRowKind::X},
    {PauseRow::PosSensorsY, 9u, WidgetRowKind::Y},
    {PauseRow::PosSensorsScale, 9u, WidgetRowKind::Scale},
    {PauseRow::PosDriftMode, 10u, WidgetRowKind::Mode},
    {PauseRow::PosDriftX, 10u, WidgetRowKind::X},
    {PauseRow::PosDriftY, 10u, WidgetRowKind::Y},
    {PauseRow::PosDriftScale, 10u, WidgetRowKind::Scale},
    {PauseRow::PosGforceMode, 11u, WidgetRowKind::Mode},
    {PauseRow::PosGforceX, 11u, WidgetRowKind::X},
    {PauseRow::PosGforceY, 11u, WidgetRowKind::Y},
    {PauseRow::PosGforceScale, 11u, WidgetRowKind::Scale},
    {PauseRow::PosDragMode, 12u, WidgetRowKind::Mode},
    {PauseRow::PosDragX, 12u, WidgetRowKind::X},
    {PauseRow::PosDragY, 12u, WidgetRowKind::Y},
    {PauseRow::PosDragScale, 12u, WidgetRowKind::Scale},
    {PauseRow::PosGearOnlyMode, 13u, WidgetRowKind::Mode},
    {PauseRow::PosGearOnlyX, 13u, WidgetRowKind::X},
    {PauseRow::PosGearOnlyY, 13u, WidgetRowKind::Y},
    {PauseRow::PosGearOnlyScale, 13u, WidgetRowKind::Scale},
}};

}  // namespace

const SettingsStrings& settings_strings(Lang lang) noexcept {
    switch (lang) {
        case Lang::En:
            return detail::settings_lang_en();
        case Lang::Fr:
            return detail::settings_lang_fr();
        case Lang::De:
            return detail::settings_lang_de();
        case Lang::It:
            return detail::settings_lang_it();
        case Lang::Es:
            return detail::settings_lang_es();
        case Lang::Pt:
            return detail::settings_lang_pt();
        case Lang::Pl:
            return detail::settings_lang_pl();
        case Lang::Ru:
            return detail::settings_lang_ru();
        case Lang::Ko:
            return detail::settings_lang_ko();
        case Lang::Ja:
            return detail::settings_lang_ja();
        case Lang::Zh:
            return detail::settings_lang_zh();
        case Lang::ZhTw:
            return detail::settings_lang_zh_tw();
        case Lang::Tr:
            return detail::settings_lang_tr();
    }
    return detail::settings_lang_en();
}

std::array<const char*, kLangCount + 1u> language_picker_options(Lang lang) noexcept {
    std::array<const char*, kLangCount + 1u> out{};
    out[0] = settings_strings(lang).options.language_auto;
    for (std::size_t i = 0; i < kLangCount; ++i) {
        out[i + 1u] = kLanguageAutonyms[i];
    }
    return out;
}

std::optional<LocalizedRowId> localized_row_id_for(PauseRow row) noexcept {
    for (const auto& entry : kPauseRowIdMap) {
        if (entry.pause_row == row) return entry.row_id;
    }
    return std::nullopt;
}

std::optional<SettingsSection> settings_section_for(PauseRow row) noexcept {
    for (const auto& entry : kSectionMap) {
        if (entry.first_row == row) return entry.section;
    }
    return std::nullopt;
}

std::optional<HudLayoutRowStrings> localized_hud_layout_row(Lang lang, PauseRow row) {
    const auto& hl = settings_strings(lang).hud_layout;
    if (row == PauseRow::PosCoreX) {
        return HudLayoutRowStrings{hl.sections[0], hl.core_x_label, hl.core_pos_help};
    }
    if (row == PauseRow::PosCoreY) {
        return HudLayoutRowStrings{"", hl.core_y_label, hl.core_pos_help};
    }
    if (row == PauseRow::PosCoreScale) {
        return HudLayoutRowStrings{"", hl.core_size_label, hl.core_size_help};
    }
    for (const auto& m : kHudWidgetRows) {
        if (m.row != row) continue;
        const std::string name(hl.names[m.widget_idx]);
        switch (m.kind) {
            case WidgetRowKind::Mode:
                return HudLayoutRowStrings{hl.sections[m.widget_idx], hl.custom_position_label,
                                           hl.widget_custom_pos_help};
            case WidgetRowKind::X:
                return HudLayoutRowStrings{"", name + hl.x_suffix, hl.widget_xy_help};
            case WidgetRowKind::Y:
                return HudLayoutRowStrings{"", name + hl.y_suffix, hl.widget_xy_help};
            case WidgetRowKind::Scale:
                return HudLayoutRowStrings{"", name + hl.size_suffix, hl.widget_size_help};
        }
    }
    return std::nullopt;
}

}  // namespace mt
