// Native VISE script-thread particle effects for exhaust flames
// (veh_exhaust_quickshift / veh_exhaust_backfire) and exhaust smoke on real
// vehicle exhaust bone sockets (exhaust .. exhaust_16).
#pragma once

#include <vise.h>

#include <cstdint>

#include "core/config.hpp"

namespace mt::plugin {

// Pre-requests the core PTFX asset so exhaust flames fire immediately on first trigger.
void exhaust_fx_preload(const vise_host_api_v1* host);

// Clears cached vehicle exhaust bone sockets (call on vehicle exit/switch or mod-shop close).
void exhaust_fx_invalidate_cache();

// Fires a non-looped exhaust flame pulse on the vehicle's active exhaust outlets.
void exhaust_fx_trigger_flame(const vise_host_api_v1* host, std::uint64_t veh_lo, std::uint64_t veh_hi,
                              ExhaustFlameMode mode, float scale);

// Fires an exhaust smoke puff on the vehicle's active exhaust outlets (great for diesels/trucks).
void exhaust_fx_trigger_smoke(const vise_host_api_v1* host, std::uint64_t veh_lo, std::uint64_t veh_hi,
                              bool heavy_truck);

}  // namespace mt::plugin
