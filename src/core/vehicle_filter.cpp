#include "core/vehicle_filter.hpp"

#include <algorithm>
#include <array>

namespace mt {
namespace {

// Vehicle classes from VEHICLE::GET_VEHICLE_CLASS that are always excluded:
// 13 Cycles, 14 Boats, 15 Helicopters, 16 Planes, 21 Trains.
// Class 8 (Motorcycles) is intentionally allowed; scooters/mopeds are filtered by model hash.
[[nodiscard]] constexpr bool is_excluded_vehicle_class(std::int32_t vclass) noexcept {
    return vclass == 13 || vclass == 14 || vclass == 15 || vclass == 16 || vclass == 21;
}

// Heavy trucks & utility equipment: 10 Industrial, 11 Utility, 20 Commercial.
[[nodiscard]] constexpr bool is_heavy_truck_class(std::int32_t vclass) noexcept {
    return vclass == 10 || vclass == 11 || vclass == 20;
}

}  // namespace

bool is_factory_turbo_model(std::uint64_t model_hash) noexcept {
    if (model_hash == 0u) return false;
    static constexpr auto kFactoryTurbo = std::to_array<std::uint64_t>({
        model_hash64("akane"),        model_hash64("baller8"),      model_hash64("bandito"),
        model_hash64("banshee"),      model_hash64("bison1800"),    model_hash64("bison3800"),
        model_hash64("caracara4x4"),  model_hash64("carbonizzare"), model_hash64("comet7"),
        model_hash64("coquette4"),    model_hash64("dubsta"),       model_hash64("elegy"),
        model_hash64("emerus"),       model_hash64("furia"),        model_hash64("gresleyxt"),
        model_hash64("greta"),        model_hash64("hellion"),      model_hash64("infernus2"),
        model_hash64("italirsx"),     model_hash64("jugular"),      model_hash64("marshall"),
        model_hash64("patriot3"),     model_hash64("penumbra"),     model_hash64("penumbraff"),
        model_hash64("sandking_4dr"), model_hash64("speedo"),       model_hash64("spritz"),
        model_hash64("sugoi"),        model_hash64("sultan"),       model_hash64("thrax"),
        model_hash64("toros"),        model_hash64("vitello"),      model_hash64("vstr"),
        model_hash64("willard"),      model_hash64("zorrusso"),
    });
    return std::ranges::any_of(kFactoryTurbo, [model_hash](std::uint64_t h) { return h == model_hash; });
}

bool is_excluded_non_geared_model(std::uint64_t model_hash) noexcept {
    if (model_hash == 0u) return false;
    static constexpr auto kExcluded = std::to_array<std::uint64_t>({
        // Planes
        model_hash64("216cstreamer"),
        model_hash64("crake"),
        model_hash64("dodo"),
        model_hash64("duster"),
        model_hash64("duster2"),
        model_hash64("dzy200"),
        model_hash64("dzy80"),
        model_hash64("jet"),
        model_hash64("jet2"),
        model_hash64("lazer"),
        model_hash64("mallard"),
        model_hash64("mammatus"),
        model_hash64("nimbus"),
        model_hash64("shamal"),
        // Helicopters
        model_hash64("buzzard"),
        model_hash64("cargobob"),
        model_hash64("maverick"),
        model_hash64("polmav"),
        model_hash64("seasparrow"),
        model_hash64("supervolito"),
        model_hash64("swift"),
        model_hash64("valkyrie"),
        model_hash64("volatus"),
        // Boats & watercraft
        model_hash64("airgator"),
        model_hash64("azure"),
        model_hash64("blade500"),
        model_hash64("bombora"),
        model_hash64("calder"),
        model_hash64("clarion"),
        model_hash64("coastguard"),
        model_hash64("cretacean"),
        model_hash64("dibnah"),
        model_hash64("dinghy"),
        model_hash64("flatdeck"),
        model_hash64("fortune"),
        model_hash64("hemming"),
        model_hash64("inflatableflamingo"),
        model_hash64("inflatabletowring"),
        model_hash64("jetmax"),
        model_hash64("kayak"),
        model_hash64("lurepredator"),
        model_hash64("marquis"),
        model_hash64("nepa"),
        model_hash64("pontoon"),
        model_hash64("predator"),
        model_hash64("rhode"),
        model_hash64("seacab"),
        model_hash64("seaenchantress"),
        model_hash64("seashark"),
        model_hash64("seashark2"),
        model_hash64("seashark3"),
        model_hash64("sedna"),
        model_hash64("shasa"),
        model_hash64("skivvy"),
        model_hash64("speeder"),
        model_hash64("speeder700gt"),
        model_hash64("squalo"),
        model_hash64("submersible"),
        model_hash64("suntrap"),
        model_hash64("tao"),
        model_hash64("torlan"),
        model_hash64("toro"),
        model_hash64("tropic"),
        model_hash64("tug"),
        model_hash64("yakuruna"),
        // Trains
        model_hash64("freight"),
        model_hash64("freightcar"),
        model_hash64("freightgrain"),
        model_hash64("metrotrain2"),
        model_hash64("train"),
        model_hash64("traincar2"),
        // Bicycles
        model_hash64("bmx"),
        model_hash64("cruiser"),
        model_hash64("crusher"),
        model_hash64("erode"),
        model_hash64("fixter"),
        model_hash64("inductor"),
        model_hash64("lombike"),
        model_hash64("scorcher"),
        model_hash64("tribike"),
        model_hash64("tribike2"),
        model_hash64("tribike3"),
        // Scooters, mopeds & wheelchairs
        model_hash64("eboost"),
        model_hash64("escooter"),
        model_hash64("faggio"),
        model_hash64("faggio2"),
        model_hash64("faggio3"),
        model_hash64("kickscooter"),
        model_hash64("mobilityscooter"),
        model_hash64("moped"),
        model_hash64("nimbe"),
        model_hash64("ragno"),
        model_hash64("scooter"),
        model_hash64("wheelchair"),
    });
    return std::ranges::any_of(kExcluded, [model_hash](std::uint64_t h) { return h == model_hash; });
}

VehicleEligibilityResult evaluate_vehicle_eligibility(const VehicleEligibilityInput& in) noexcept {
    VehicleEligibilityResult res{};
    res.model_excluded = is_excluded_non_geared_model(in.model_hash);

    const bool excluded_flag = in.in_boat || in.is_bicycle || in.is_boat || in.is_jetski || in.is_heli || in.is_plane ||
                               in.is_train || res.model_excluded;
    const bool excluded_class = is_excluded_vehicle_class(in.vehicle_class);
    const bool disallowed_type = in.type_probes_ok && !in.is_car && !in.is_bike && !in.is_quadbike;

    if (excluded_flag || excluded_class || disallowed_type) {
        return res;
    }

    if (in.has_ecs_id && !in.has_ecs_gearbox) {
        res.no_ecs_gearbox = true;
        return res;
    }

    res.eligible = true;
    res.heavy_truck = is_heavy_truck_class(in.vehicle_class);
    res.is_motorcycle = in.is_bike || in.vehicle_class == 8;
    return res;
}

}  // namespace mt
