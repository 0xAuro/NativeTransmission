// Game facts for supported title build 1.0.2.1.
//
// All values come from Manual-6's SPEC.md by jackonick (GPL-3.0-or-later),
// https://github.com/jackonick/Manual-6, commit b81bb19. What each value means,
// where it came from and how sure we are: docs/facts/.
// RVAs are relative to the image base; VISE's target_image() gives the base.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace mt::game {

inline constexpr std::string_view kSupportedBuild = "1.0.2.1";

// ---- Gearbox update ----------------------------------------------------------
// rcx = gearbox, xmm1 = throttle 0..1, xmm2 = idle rad/s, xmm3 = top rad/s,
// 5th arg ([rsp+0x28] at entry) = engine speed rad/s, then 9 more stack args
// (14 in all); returns nothing its caller reads. Signature: plugin/gearbox_hook.cpp.
inline constexpr std::uint64_t kGearboxUpdateRva = 0x5199c60;
// push r15; push r14; push r13; push r12
inline constexpr std::array<std::uint8_t, 8> kGearboxUpdatePrologue = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54};

// ---- Engine CPad setters (1.0.2.1; used on hosts without GameInput IAT) ------
// void __fastcall pad_set_button(void* pad, u32 button_idx, u32 pressed_nonzero)
inline constexpr std::uint64_t kPadSetButtonRva = 0x439eeb0;
// mov eax, 1; shlx eax, eax, edx; test r8d, r8d; jz +0x10
inline constexpr std::array<std::uint8_t, 13> kPadSetButtonPrologue = {0xb8, 0x01, 0x00, 0x00, 0x00, 0xc4, 0xe2,
                                                                       0x69, 0xf7, 0xc0, 0x45, 0x85, 0xc0};
// void __fastcall pad_set_trigger(void* pad, u32 trigger_idx, f32 pull, f32 rest, f32 end)
inline constexpr std::uint64_t kPadSetTriggerRva = 0x439eef0;
// push rsi; push rdi; sub rsp, 0x28; vmovaps xmm0, xmm2
inline constexpr std::array<std::uint8_t, 10> kPadSetTriggerPrologue = {0x56, 0x57, 0x48, 0x83, 0xec,
                                                                        0x28, 0xc5, 0xf8, 0x28, 0xc2};

// ---- Gearbox fields (offsets from the gearbox pointer) -----------------------
namespace gearbox {
inline constexpr std::uint32_t kRatios = 0x28;         // ptr to f32 per gear index
inline constexpr std::uint32_t kDriveState = 0x50;     // i32: 0 full, 1/2 full unless no torque, 3 none, 4 x clutch
inline constexpr std::uint32_t kClutchNow = 0x58;      // f32
inline constexpr std::uint32_t kClutchTarget = 0x60;   // f32
inline constexpr std::uint32_t kShiftProgress = 0x70;  // f32 (0 = not shifting; reset when rejecting spurious target)
inline constexpr std::uint32_t kFinalDrive = 0x78;     // f32
inline constexpr std::uint32_t kEngaged = 0xc4;        // i32
inline constexpr std::uint32_t kWanted = 0xcc;         // i32
inline constexpr std::uint32_t kCount = 0xd4;          // i32
inline constexpr std::uint32_t kHighest = 0xd8;        // i32
inline constexpr std::uint32_t kLowest = 0xdc;         // i32
inline constexpr std::uint32_t kReverse = 0xe4;        // i32, -1 = none
inline constexpr std::uint32_t kFirst = 0xe8;          // i32

inline constexpr std::int32_t kDriveStateNone = 3;    // no torque to the wheels (the clutch)
inline constexpr std::int32_t kDriveStateClutch = 4;  // wheel torque scaled by kClutchNow
}  // namespace gearbox

// ---- ECS component accessors & mid-function hook RVAs (1.0.2.1, MIT Kerosene) ----
namespace ecs {
inline constexpr std::uint64_t kVehicleResolveRva = 0x00D35050;    // CVehicle* (const guid16*)
inline constexpr std::uint64_t kElectricCheckRva = 0x00575280;     // electric powertrain check
inline constexpr std::uint64_t kTransCompRva = 0x05056860;         // trans component (+0x10 = gearbox)
inline constexpr std::uint64_t kEngineCompRva = 0x050572A0;        // engine component (+0xf0 = engine array)
inline constexpr std::uint64_t kControlCompRva = 0x04EC2D10;       // vehicle control component
inline constexpr std::uint64_t kLightsCompRva = 0x04E9DBE0;        // vehicle lights component (CVehicleLights)
inline constexpr std::uint64_t kLightsSetChannelRva = 0x019B8E40;  // (comp, &key, prio, on, 0, 0, &scratch)
inline constexpr std::uint32_t kLightKeyReverse = 0x6AD8E078u;     // reverse backup lamps channel key
inline constexpr std::uint8_t kLightPrioScript = 4u;               // script-override priority (matches brake lights)
inline constexpr std::uint64_t kPedalWriteRva = 0x05299A50;        // (ctrl, action, float[2], count, duration_ms)
inline constexpr std::uint64_t kAudioCompRva = 0x0506C3D0;         // audio owner component
inline constexpr std::uint64_t kAudioVoiceFindRva = 0x04DD9C70;    // find audio voice by joaat
inline constexpr std::uint64_t kExhaustEventRva = 0x008407B0;      // trigger native exhaust audio event
inline constexpr std::uint64_t kGearShiftSoundRva = 0x00F91560;    // play native mechanical gear/clutch shift sound
inline constexpr std::uint64_t kOutsideTempRva = 0x0AB46358;       // f32 ambient temperature (C)
inline constexpr std::uint64_t kVoltageRunRva = 0x06178C1C;        // f32 alternator voltage
inline constexpr std::uint64_t kVoltageOffRva = 0x06178C0C;        // f32 battery voltage

// Mid-function hook sites (verified against byte signatures before patching).
inline constexpr std::uint64_t kAudioRpmMidRva = 0x0083EA47;        // free-rev neutral audio RPM pitch
inline constexpr std::uint64_t kAudioVolumesRva = 0x0083CAD0;       // continuous engine/exhaust dB mixer (MIT DriveLab)
inline constexpr std::uint64_t kExhaustReverbMidRva = 0x008409E6;   // exhaust event CreateAndPlaySound site
inline constexpr std::uint64_t kAudioMixMidRva = 0x0500604C;        // vehicle audio mix / turbo / lift
inline constexpr std::uint64_t kAudioInitAddEnvIdRva = 0x052B3020;  // void (audSoundInitParams*, u32 id)
inline constexpr std::uint64_t kWheelReadMidRva = 0x05198ABF;       // per-wheel speed telemetry
inline constexpr std::uint64_t kWheelBrakeMidRva = 0x051911F8;      // per-wheel brake / line-lock / ESC
inline constexpr std::uint64_t kGearboxWantedClampMidRva = 0x0519AE0A;  // clamp auto-shift wanted write to [lo, hi]
inline constexpr std::uint64_t kEngineTorqueRva = 0x0519CF90;  // float (engine, speed, boost) torque (MIT DriveLab)
inline constexpr std::uint64_t kTyrePrepareRva = 0x05191270;   // tyre solver prep (wheel + 0xbe0 grip, MIT DriveLab)
inline constexpr std::uint64_t kSteerWheelsRva = 0x05135CA0;   // wheel steer step (wheel + 0x12bc angle, MIT DriveLab)
inline constexpr std::uint64_t kDashboardMidRva = 0x03D3D80E;  // 51-float dashboard publish
inline constexpr std::uint64_t kDisableCtrlImplRva = 0x04BED290;    // PAD::DISABLE_CONTROL_ACTION impl
inline constexpr std::uint64_t kDisableCtrlHashRva = 0x04BC9534;    // embedded hash 0xF863094301664992
inline constexpr std::uint64_t kOpenListMenuImplRva = 0x044F2E80;   // HUD::_OPEN_LIST_MENU_AT_COORDS impl
inline constexpr std::uint64_t kOpenListMenuHashRva = 0x044C136B;   // embedded hash 0x99E3B31A96BBCDB7
inline constexpr std::uint64_t kCloseListMenuImplRva = 0x044F71F0;  // HUD::_CLOSE_LIST_MENU impl
inline constexpr std::uint64_t kCloseListMenuHashRva = 0x044BD91F;  // embedded hash 0x147BAA06E0592E15
inline constexpr std::uint64_t kControlGetRva = 0x00B1B030;         // CControl* (u32 padIndex)
inline constexpr std::uint64_t kControlResolveRva = 0x00B1B050;     // void (CControl+0x2c0, u8[4], u32 actionHash)
inline constexpr std::uint64_t kControlInputGetRva = 0x0501BDD0;  // CInput* (table_308, u8 gen_2a45, u16 idx, u8 layer)

inline constexpr std::uint32_t kInputVehAccelerateHash = 0x5B9FD4E2u;  // joaat("INPUT_VEH_ACCELERATE")
inline constexpr std::uint32_t kInputVehBrakeHash = 0x6E1F639Bu;       // joaat("INPUT_VEH_BRAKE")
inline constexpr std::uint32_t kInputVehMoveLrHash = 0xF1E2852Cu;      // joaat("INPUT_VEH_MOVE_LR")

inline constexpr std::uint32_t kPedalGasKey = 0xEA0151DCu;
inline constexpr std::uint32_t kPedalBrakeKey = 0x0E83633Cu;
inline constexpr std::uint32_t kExhaustPopHash = 0x5F6B9093u;
inline constexpr std::uint32_t kExhaustLiftHash = 0xD09AE492u;
inline constexpr std::uint32_t kExhaustCrackleHash = 0x4F40F76Cu;
inline constexpr std::uint32_t kExhaustDownshiftHash = 0x5BBB19E3u;
inline constexpr std::uint32_t kTurboVoiceHash = 0x63CB9F3Eu;  // joaat("turbo")
}  // namespace ecs

// ---- Natives (called by hash through VISE) -----------------------------------
namespace native {
inline constexpr std::uint64_t kPlayerPedId = 0x6471F11FF69D8A77ull;  // () -> ped (2 cells)
inline constexpr std::uint64_t kIsPedSittingInAnyVehicle = 0x124601077D955A79ull;
inline constexpr std::uint64_t kIsPedOnFoot = 0x4C80A64DFE011982ull;
inline constexpr std::uint64_t kGetVehiclePedIsIn = 0xE5D157829F6B52FEull;          // (ped, last) -> veh (2 cells)
inline constexpr std::uint64_t kGetEntityModel = 0x6DEF2C9A2589560Cull;             // (entity) -> u64 model hash
inline constexpr std::uint64_t kIsPedInAnyBoat = 0xF73BB8B4588F1292ull;             // (ped) -> bool
inline constexpr std::uint64_t kIsThisModelACar = 0x53852E42645E00E9ull;            // (u64 hash) -> bool
inline constexpr std::uint64_t kIsThisModelABike = 0xDEDA33888CCE42E0ull;           // (u64 hash) -> bool
inline constexpr std::uint64_t kIsThisModelABicycle = 0xD7CA5AE9D45F5198ull;        // (u64 hash) -> bool
inline constexpr std::uint64_t kIsThisModelAQuadbike = 0xEAFCEB0E8164EABFull;       // (u64 hash) -> bool
inline constexpr std::uint64_t kIsThisModelABoat = 0xA48BC4EA86630383ull;           // (u64 hash) -> bool
inline constexpr std::uint64_t kIsThisModelAJetski = 0xB9874E62FB539C94ull;         // (hash) -> bool
inline constexpr std::uint64_t kIsThisModelAHeli = 0x6241EB3F464A92E9ull;           // (hash) -> bool
inline constexpr std::uint64_t kIsThisModelAPlane = 0x535078529427C5E3ull;          // (hash) -> bool
inline constexpr std::uint64_t kIsThisModelATrain = 0x3E120E8B03F73707ull;          // (hash) -> bool
inline constexpr std::uint64_t kGetVehicleClass = 0xB9A1D69F41F0839Eull;            // (veh) -> int class
inline constexpr std::uint64_t kSetVehicleBrake = 0xA1F1DEE0AEDBD5CFull;            // (veh, toggle) -> void
inline constexpr std::uint64_t kSetVehicleHandbrake = 0x3B1668EF6E41AE51ull;        // (veh, toggle) -> void
inline constexpr std::uint64_t kSetVehicleBrakeLights = 0x50DA6AD7E0691AF6ull;      // (veh, toggle) -> void
inline constexpr std::uint64_t kGetVehicleEngineHealth = 0xBC4DDF7E6F240053ull;     // (veh) -> float
inline constexpr std::uint64_t kSetVehicleEngineHealth = 0x74B9AB107423A466ull;     // (veh, float) -> void
inline constexpr std::uint64_t kGetIsVehicleEngineRunning = 0xD33613CFE552CF8Aull;  // (veh) -> bool
inline constexpr std::uint64_t kSetVehicleEngineOn =
    0x3465D18749B305EBull;                                           // (veh, on, instantly, noAutoStart) -> void
inline constexpr std::uint64_t kIsPedArmed = 0xF5C1568E3496F097ull;  // (ped, typeFlags) -> bool
inline constexpr std::uint64_t kIsPedMobilePhoneActive = 0x7030AF245D52AA90ull;         // (ped) -> bool
inline constexpr std::uint64_t kIsPedRunningMobilePhoneTask = 0x7D0DA88AD501AD08ull;    // (ped, bool) -> bool
inline constexpr std::uint64_t kIsCellCamActiveForPed = 0xE2EB7E2EB1B8BA6Cull;          // (ped) -> bool
inline constexpr std::uint64_t kGetPedInVehicleSeat = 0x8F49AC9944BF22DDull;            // (veh, seat) -> ped (2 cells)
inline constexpr std::uint64_t kIsPedBeingJacked = 0x20E676EC65B6801Dull;               // (ped) -> bool
inline constexpr std::uint64_t kGetPedsJacker = 0x93E1FB3064ED723Cull;                  // (ped) -> ped (2 cells)
inline constexpr std::uint64_t kGetPedIsBeingGrappled = 0x4A74FBEAC42030DAull;          // (ped) -> bool
inline constexpr std::uint64_t kGetPedGrappleState = 0x68E5597FDCEE0EA2ull;             // (ped) -> int
inline constexpr std::uint64_t kGetVehiclePetrolCapAndLevel = 0x9D3825FF88C2ACF0ull;    // (veh, float*, float*) -> void
inline constexpr std::uint64_t kGetEntitySpeedVector = 0x95BE623A0D24F67Eull;           // (ent, relative) -> vec3
inline constexpr std::uint64_t kGetEntityForwardVector = 0xA44F6468DBED263Full;         // (ent) -> vec3 forward
inline constexpr std::uint64_t kGetEntityBoneIndexByName = 0x3893EDB145357016ull;       // (ent, hash) -> int
inline constexpr std::uint64_t kGetWorldPosOfEntityBone = 0xCB97E35A7D305AF1ull;        // (ent, bone) -> vec3
inline constexpr std::uint64_t kGetOffsetFromEntityGivenWorld = 0xD3651963B68394E5ull;  // (ent, x, y, z) -> vec3
inline constexpr std::uint64_t kGetOffsetFromEntityInWorld = 0x4F1ED7B7E7660CD7ull;     // (ent, ox, oy, oz) -> vec3
inline constexpr std::uint64_t kGetInteriorFromEntity = 0xA89B909E4BE89767ull;          // (ent) -> int interior
inline constexpr std::uint64_t kStartSyncLosProbe = 0x5CE1AA79C886F927ull;   // (from, to, flags, ign, opt) -> int
inline constexpr std::uint64_t kGetShapeTestResult = 0xAEF704E212175383ull;  // (h, hit*, end*, nrm*, ent*, b) -> int
inline constexpr std::uint64_t kHasNamedPtfxAssetLoaded = 0x6EC70A299A448D0Dull;  // (hash) -> bool
inline constexpr std::uint64_t kRequestNamedPtfxAsset = 0x43F2B1700D4DCAC4ull;    // (hash) -> void
inline constexpr std::uint64_t kUseParticleFxAsset = 0x3DCB22ED5EF24F80ull;       // (hash) -> void
inline constexpr std::uint64_t kStartPtfxNonLoopedOnEntity =
    0xECCBF9DEA3198DF7ull;  // (fx, ent, off, rot, scale, ...) -> int
inline constexpr std::uint64_t kGetEntitySpeed = 0x5ACC207E04945AEFull;
inline constexpr std::uint64_t kGetEntityMass = 0xA558E927B96DD88Cull;             // (ent) -> float mass (kg)
inline constexpr std::uint64_t kIsScreenFadedOut = 0x20D007B80AB8D37Full;          // () -> bool
inline constexpr std::uint64_t kGetIsLoadingScreenActive = 0x6F9A64F38E2B40A7ull;  // () -> bool
inline constexpr std::uint64_t kIsGameplayCamRendering = 0xB7CB1BED799F158Eull;    // () -> bool
// GRAPHICS::_DRAW_SCRIPT_SPRITE_WITH_UV: dict key u64, texture hash u32, centre x, centre y, w, h (screen
// shares), heading (rad), r, g, b, a (0..255 ints), u1, v1, u2, v2 -> nothing (VISE's UI kit).
inline constexpr std::uint64_t kDrawScriptSpriteWithUv = 0x9F47B86CD5A28148ull;
inline constexpr std::uint64_t kGetFrameCount = 0x030EFF3E882056A7ull;       // MISC::GET_FRAME_COUNT () -> int
inline constexpr std::uint64_t kGetRainLevel = 0x3ECFDDB46CE4A0B3ull;        // MISC::GET_RAIN_LEVEL () -> float (0..1)
inline constexpr std::uint64_t kGetRainPuddleLevel = 0xDBF781FADEF18E60ull;  // MISC::_GET_RAIN_PUDDLE_LEVEL () -> float
inline constexpr std::uint64_t kGetEntitySubmergedLevel =
    0xC02617CEB5883C08ull;  // ENTITY::GET_ENTITY_SUBMERGED_LEVEL (ent) -> float (0..1)
inline constexpr std::uint64_t kIsWaypointActive = 0x3954A11BDFD4E440ull;  // MAP::IS_WAYPOINT_ACTIVE () -> bool
// HUD::* native UI prompt lifecycle (uses game's own internal UI lock, immune to host TTAS spinfix on 0x4B40)
inline constexpr std::uint64_t kUiPromptRegisterBegin = 0xA5AE6BE6FB06821Bull;     // () -> i32 handle
inline constexpr std::uint64_t kUiPromptSetType = 0x6406DC4E0B5A3BAFull;           // (i32, i32) -> void
inline constexpr std::uint64_t kUiPromptSetControlAction = 0x6B5F7DA74ACAD48Bull;  // (i32, u32) -> void
inline constexpr std::uint64_t kUiPromptSetStandardMode = 0x66888BE43399A986ull;   // (i32, i32) -> void
inline constexpr std::uint64_t kUiPromptSetText = 0x62CFE87AB90C8339ull;           // (i32, u32 label_hash) -> void
inline constexpr std::uint64_t kUiPromptEndRegistration = 0x5DD527460855D969ull;   // (i32) -> void
inline constexpr std::uint64_t kUiPromptDelete = 0xB2EC30A6FF121772ull;            // (i32) -> void
inline constexpr std::uint64_t kUiPromptIsValid = 0x22EA7656CB8B9604ull;           // (i32) -> bool
inline constexpr std::uint64_t kUiPromptSetPriority = 0x2F2E9D7635DB0AD7ull;       // (i32, i32) -> void
// VEHICLE::_SET_VEHICLE_CONTROL_INPUT_FLOAT (veh, key_u64, f32, i32) -> void
inline constexpr std::uint64_t kSetVehicleControlInputFloat = 0x67ECBD982B3D09A5ull;
// VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE (veh_lo, veh_hi, u32 slot_hash) -> u32 item_hash
inline constexpr std::uint64_t kGetCurrentModItemInSlotOnVehicle = 0x5F92584040AFFA8Bull;
// PAD::SET_CONTROL_SHAKE (i32 pad_index, i32 duration_ms, i32 frequency_0_255) -> void
inline constexpr std::uint64_t kPadSetControlShake = 0xECA72F2AB74C7793ull;
// PAD::STOP_CONTROL_SHAKE (i32 pad_index) -> void
inline constexpr std::uint64_t kPadStopControlShake = 0xA1732372C73E95CFull;
// LOCALIZATION::GET_CURRENT_LANGUAGE () -> u32 (joaat32 language hash or legacy id)
inline constexpr std::uint64_t kGetCurrentLanguage = 0x397CA033246E825Aull;
}  // namespace native

// ---- Verified CVehicleModComponent drivetrain slot hashes (1.0.2.1) ----------
// Stock vehicles return 0x00000000 in these slots; any upgrade returns a non-zero item hash.
namespace mod_slot {
inline constexpr std::uint32_t kEngine = 0x1324C9DAu;        // Engine Upgrade Stage 1-4
inline constexpr std::uint32_t kTransmission = 0x03BC4FB4u;  // Transmission Upgrade Level 1-3
inline constexpr std::uint32_t kInduction = 0xDA2AA669u;     // Induction / Turbo Upgrade
}  // namespace mod_slot

// ---- Control action hashes for VISE GameUI prompt_show_for() -----------------
inline constexpr std::uint32_t kInputContextA = 0x5181713Du;
inline constexpr std::uint32_t kInputContextB = 0x3B24C470u;
inline constexpr std::uint32_t kInputContextX = 0xE3BF959Bu;
inline constexpr std::uint32_t kInputContextY = 0xD51B784Fu;
inline constexpr std::uint32_t kInputLookBehind = 0x9959A6F0u;

// ---- Camera-menu prompt manager (fallback when prompt_stack_snapshot absent) --
inline constexpr std::uint64_t kPromptMgrGlobalRva = 0xA9B3E18;  // ptr to prompt manager
inline constexpr std::uint64_t kRegisterPromptRva = 0x417E80;    // (mgr, hash, ctx) -> ptr
inline constexpr std::uint32_t kNativeFpPromptHash = 0x5596A781u;

// ---- Tuning from Manual-6 ----------------------------------------------------
inline constexpr float kOverRevLimit = 1.15f;  // refuse a downshift above 115% of top speed (xmm3, the redline)

}  // namespace mt::game
