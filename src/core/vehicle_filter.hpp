// Pure vehicle eligibility and model classification helpers (no Windows/VISE deps).
#pragma once

#include <cstdint>
#include <string_view>

namespace mt {

namespace detail {

[[nodiscard]] constexpr std::uint8_t model_lower(char c) noexcept {
    if (c == '\\') return static_cast<std::uint8_t>('/');
    const auto u = static_cast<std::uint8_t>(static_cast<unsigned char>(c));
    if (u >= static_cast<std::uint8_t>('A') && u <= static_cast<std::uint8_t>('Z')) {
        return static_cast<std::uint8_t>(u + static_cast<std::uint8_t>('a' - 'A'));
    }
    return u;
}

[[nodiscard]] constexpr std::uint64_t rotl64(std::uint64_t x, std::uint32_t r) noexcept {
    return (x << r) | (x >> (64u - r));
}

[[nodiscard]] constexpr std::uint64_t fmix64(std::uint64_t k) noexcept {
    k ^= k >> 33u;
    k *= 0xff51afd7ed558ccdULL;
    k ^= k >> 33u;
    k *= 0xc4ceb9fe1a85ec53ULL;
    k ^= k >> 33u;
    return k;
}

}  // namespace detail

// Case-insensitive ASCII 64-bit MurmurHash3_x64_128 (seed 0, low 64 bits),
// matching title build 1.0.2.1 ENTITY::GET_ENTITY_MODEL / CModelInfo hash keys.
[[nodiscard]] constexpr std::uint64_t model_hash64(std::string_view text) noexcept {
    constexpr std::uint64_t kC1 = 0x87c37b91114253d5ULL;
    constexpr std::uint64_t kC2 = 0x4cf5ad432745937fULL;

    const std::size_t len = text.size();
    const std::size_t nblocks = len / 16u;
    std::uint64_t h1 = 0u;
    std::uint64_t h2 = 0u;

    for (std::size_t i = 0u; i < nblocks; ++i) {
        std::uint64_t k1 = 0u;
        std::uint64_t k2 = 0u;
        const std::size_t base = i * 16u;
        for (std::size_t b = 0u; b < 8u; ++b) {
            k1 |= static_cast<std::uint64_t>(detail::model_lower(text[base + b])) << (b * 8u);
            k2 |= static_cast<std::uint64_t>(detail::model_lower(text[base + 8u + b])) << (b * 8u);
        }

        k1 *= kC1;
        k1 = detail::rotl64(k1, 31u);
        k1 *= kC2;
        h1 ^= k1;

        h1 = detail::rotl64(h1, 27u);
        h1 += h2;
        h1 = h1 * 5u + 0x52dce729ULL;

        k2 *= kC2;
        k2 = detail::rotl64(k2, 33u);
        k2 *= kC1;
        h2 ^= k2;

        h2 = detail::rotl64(h2, 31u);
        h2 += h1;
        h2 = h2 * 5u + 0x38495ab5ULL;
    }

    const std::size_t tail = nblocks * 16u;
    const std::size_t rem = len & 15u;
    std::uint64_t k1 = 0u;
    std::uint64_t k2 = 0u;
    for (std::size_t b = 0u; b < rem && b < 8u; ++b) {
        k1 |= static_cast<std::uint64_t>(detail::model_lower(text[tail + b])) << (b * 8u);
    }
    for (std::size_t b = 8u; b < rem; ++b) {
        k2 |= static_cast<std::uint64_t>(detail::model_lower(text[tail + b])) << ((b - 8u) * 8u);
    }
    if (rem > 8u) {
        k2 *= kC2;
        k2 = detail::rotl64(k2, 33u);
        k2 *= kC1;
        h2 ^= k2;
    }
    if (rem > 0u) {
        k1 *= kC1;
        k1 = detail::rotl64(k1, 31u);
        k1 *= kC2;
        h1 ^= k1;
    }

    h1 ^= static_cast<std::uint64_t>(len);
    h2 ^= static_cast<std::uint64_t>(len);

    h1 += h2;
    h2 += h1;

    h1 = detail::fmix64(h1);
    h2 = detail::fmix64(h2);

    h1 += h2;
    return h1;
}

// Build 1.0.2.1 factory-turbocharged vehicles (REL 174 stock turbo bank).
[[nodiscard]] bool is_factory_turbo_model(std::uint64_t model_hash) noexcept;

// Explicit build 1.0.2.1 denylist of non-geared / excluded vehicle models:
// planes, helicopters, boats/watercraft, trains, bicycles, scooters/mopeds, and wheelchairs.
[[nodiscard]] bool is_excluded_non_geared_model(std::uint64_t model_hash) noexcept;

struct VehicleEligibilityInput {
    std::uint64_t model_hash = 0;  // 64-bit model hash from GET_ENTITY_MODEL
    std::int32_t vehicle_class = -1;
    bool in_boat = false;         // PED::IS_PED_IN_ANY_BOAT
    bool type_probes_ok = false;  // true if at least one of IS_THIS_MODEL_A_{CAR,BIKE,QUADBIKE} succeeded
    bool is_car = false;          // VEHICLE::IS_THIS_MODEL_A_CAR
    bool is_bike = false;         // VEHICLE::IS_THIS_MODEL_A_BIKE (motorcycles and scooters)
    bool is_quadbike = false;     // VEHICLE::IS_THIS_MODEL_A_QUADBIKE (ATVs/quads)
    bool is_bicycle = false;      // VEHICLE::IS_THIS_MODEL_A_BICYCLE
    bool is_boat = false;         // VEHICLE::IS_THIS_MODEL_A_BOAT
    bool is_jetski = false;       // VEHICLE::_IS_THIS_MODEL_A_JETSKI
    bool is_heli = false;         // VEHICLE::IS_THIS_MODEL_A_HELI
    bool is_plane = false;        // VEHICLE::IS_THIS_MODEL_A_PLANE
    bool is_train = false;        // VEHICLE::IS_THIS_MODEL_A_TRAIN
    bool has_ecs_id = false;      // true when ECS vehicle handle resolved
    bool has_ecs_gearbox = true;  // true when ECS transmission component is present
};

struct VehicleEligibilityResult {
    bool eligible = false;
    bool heavy_truck = false;
    bool is_motorcycle = false;
    bool model_excluded = false;
    bool no_ecs_gearbox = false;
    bool operator==(const VehicleEligibilityResult&) const = default;
};

// Decides whether NativeTransmission should activate on a vehicle:
// allows cars, trucks, SUVs, vans, buses, ATVs, and geared motorcycles while
// excluding scooters/mopeds, bicycles, wheelchairs, boats/watercraft, planes,
// helicopters, trains, and vehicles lacking an ECS transmission component.
[[nodiscard]] VehicleEligibilityResult evaluate_vehicle_eligibility(const VehicleEligibilityInput& in) noexcept;

}  // namespace mt
