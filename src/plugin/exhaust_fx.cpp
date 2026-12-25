#include "plugin/exhaust_fx.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <string_view>

#include "core/game_facts.hpp"
#include "plugin/vise_util.hpp"

namespace mt::plugin {
namespace {

constexpr std::uint32_t kPtfxCoreAsset = 0xC27BFEA1u;  // "core"

constexpr std::uint32_t joaat(std::string_view s) {
    std::uint32_t h = 0;
    for (char c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        h += static_cast<std::uint8_t>(c);
        h += (h << 10);
        h ^= (h >> 6);
    }
    h += (h << 3);
    h ^= (h >> 11);
    h += (h << 15);
    return h;
}

constexpr std::uint32_t kFxQuickshift = joaat("veh_exhaust_quickshift");
constexpr std::uint32_t kFxBackfire = joaat("veh_exhaust_backfire");
constexpr std::uint32_t kFxSmoke = joaat("veh_exhaust_start");

// Vehicle skeleton exhaust bone hashes in 1.0.2.1: exhaust, exhaust_2 .. exhaust_16.
constexpr std::array<std::uint32_t, 16> kExhaustBoneHashes = {
    0x80116E55u, 0xB5A13FD0u, 0xFEE4D256u, 0x111776BBu, 0x63571B31u, 0x7594BFACu, 0xBF06529Au, 0xD0CCF627u,
    0x1A618947u, 0x9AFE161Au, 0xD6838D20u, 0xE841B09Cu, 0xB228C46Bu, 0xC5EBEBF1u, 0x1F8B1F36u, 0x31134246u,
};

struct Outlet {
    int bone = 0;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct OutletList {
    std::array<Outlet, 8> ports{};
    std::size_t count = 0;

    void add(int bone, float x, float y, float z) {
        const float d2 = x * x + y * y + z * z;
        if (bone <= 0 || count >= ports.size() || !(d2 > 0.01f && d2 < 400.0f)) return;
        for (std::size_t i = 0; i < count; ++i) {
            const float dx = x - ports[i].x;
            const float dy = y - ports[i].y;
            const float dz = z - ports[i].z;
            if (bone == ports[i].bone || (dx * dx + dy * dy + dz * dz) < 0.0009f) return;
        }
        ports[count++] = {bone, x, y, z};
    }
};

bool g_ptfx_core_loaded = false;
std::uint64_t g_cached_outlets_lo = 0;
std::uint64_t g_cached_outlets_hi = 0;
OutletList g_cached_outlets{};

bool ensure_ptfx_loaded(const vise_host_api_v1* host) {
    if (g_ptfx_core_loaded) return true;
    vise_native_ctx_v1 c{};
    c.arg_count = 1;
    c.args[0] = kPtfxCoreAsset;
    if (call_native(host, game::native::kHasNamedPtfxAssetLoaded, c) && c.return_count >= 1 &&
        static_cast<std::uint32_t>(c.returns[0]) != 0) {
        g_ptfx_core_loaded = true;
        return true;
    }
    vise_native_ctx_v1 req{};
    req.arg_count = 1;
    req.args[0] = kPtfxCoreAsset;
    call_native(host, game::native::kRequestNamedPtfxAsset, req);
    return false;
}

inline std::uint64_t pack_vec3_xy(float x, float y) {
    return static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(x)) |
           (static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(y)) << 32u);
}

inline std::uint64_t pack_vec3_z(float z) {
    return static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(z));
}

inline void unpack_vec3(std::uint64_t xy, std::uint64_t z_slot, float& x, float& y, float& z) {
    x = std::bit_cast<float>(static_cast<std::uint32_t>(xy & 0xFFFFFFFFull));
    y = std::bit_cast<float>(static_cast<std::uint32_t>(xy >> 32u));
    z = std::bit_cast<float>(static_cast<std::uint32_t>(z_slot & 0xFFFFFFFFull));
}

OutletList find_exhaust_outlets(const vise_host_api_v1* host, std::uint64_t veh_lo, std::uint64_t veh_hi) {
    OutletList list{};
    for (std::uint32_t hash : kExhaustBoneHashes) {
        vise_native_ctx_v1 bc{};
        bc.arg_count = 3;
        bc.args[0] = veh_lo;
        bc.args[1] = veh_hi;
        bc.args[2] = hash;
        if (!call_native(host, game::native::kGetEntityBoneIndexByName, bc) || bc.return_count < 1) continue;
        const int bone = static_cast<int>(static_cast<std::uint32_t>(bc.returns[0]));
        if (bone <= 0) continue;

        vise_native_ctx_v1 wp{};
        wp.arg_count = 3;
        wp.args[0] = veh_lo;
        wp.args[1] = veh_hi;
        wp.args[2] = static_cast<std::uint64_t>(static_cast<std::uint32_t>(bone));
        if (!call_native(host, game::native::kGetWorldPosOfEntityBone, wp) || wp.return_count < 2) continue;

        vise_native_ctx_v1 loc{};
        loc.arg_count = 4;
        loc.args[0] = veh_lo;
        loc.args[1] = veh_hi;
        loc.args[2] = wp.returns[0];  // packed (wx, wy)
        loc.args[3] = wp.returns[1];  // wz
        if (!call_native(host, game::native::kGetOffsetFromEntityGivenWorld, loc) || loc.return_count < 2) continue;

        float lx = 0.0f, ly = 0.0f, lz = 0.0f;
        unpack_vec3(loc.returns[0], loc.returns[1], lx, ly, lz);
        if (!std::isfinite(lx) || !std::isfinite(ly) || !std::isfinite(lz)) continue;
        list.add(bone, lx, ly, lz);
    }
    return list;
}

const OutletList& get_cached_exhaust_outlets(const vise_host_api_v1* host, std::uint64_t veh_lo, std::uint64_t veh_hi) {
    if (g_cached_outlets_lo != veh_lo || g_cached_outlets_hi != veh_hi) {
        g_cached_outlets = find_exhaust_outlets(host, veh_lo, veh_hi);
        g_cached_outlets_lo = veh_lo;
        g_cached_outlets_hi = veh_hi;
    }
    return g_cached_outlets;
}

void spawn_on_outlets(const vise_host_api_v1* host, std::uint64_t veh_lo, std::uint64_t veh_hi, std::uint32_t fx_hash,
                      float scale, float clearance_m) {
    if (!host || (veh_lo == 0 && veh_hi == 0)) return;
    if (!ensure_ptfx_loaded(host)) return;

    const OutletList& outlets = get_cached_exhaust_outlets(host, veh_lo, veh_hi);
    if (outlets.count == 0) return;

    const float clamped_scale = std::clamp(scale, 0.25f, 2.5f);
    for (std::size_t i = 0; i < outlets.count; ++i) {
        const auto& p = outlets.ports[i];
        vise_native_ctx_v1 use{};
        use.arg_count = 1;
        use.args[0] = kPtfxCoreAsset;
        call_native(host, game::native::kUseParticleFxAsset, use);

        // RAGE 9 native ABI packs Vector3 into 2 u64 slots: (x | y<<32), (z).
        vise_native_ctx_v1 fx{};
        fx.arg_count = 13;
        fx.args[0] = fx_hash;
        fx.args[1] = veh_lo;
        fx.args[2] = veh_hi;
        fx.args[3] = pack_vec3_xy(p.x, p.y - clearance_m);
        fx.args[4] = pack_vec3_z(p.z);
        fx.args[5] = 0;  // rot (x, y)
        fx.args[6] = 0;  // rot (z)
        fx.args[7] = std::bit_cast<std::uint32_t>(clamped_scale);
        fx.args[8] = 0;   // invertX
        fx.args[9] = 0;   // invertY
        fx.args[10] = 0;  // invertZ
        fx.args[11] = 0;  // flag
        fx.args[12] = 0;  // extra
        call_native(host, game::native::kStartPtfxNonLoopedOnEntity, fx);
    }
}

}  // namespace

void exhaust_fx_preload(const vise_host_api_v1* host) {
    if (!host) return;
    (void)ensure_ptfx_loaded(host);
}

void exhaust_fx_invalidate_cache() {
    g_cached_outlets_lo = 0;
    g_cached_outlets_hi = 0;
    g_cached_outlets = {};
}

void exhaust_fx_trigger_flame(const vise_host_api_v1* host, std::uint64_t veh_lo, std::uint64_t veh_hi,
                              ExhaustFlameMode mode, float scale) {
    if (mode == ExhaustFlameMode::Off) return;
    const std::uint32_t fx = (mode == ExhaustFlameMode::Quickshift) ? kFxQuickshift : kFxBackfire;
    spawn_on_outlets(host, veh_lo, veh_hi, fx, scale, 0.08f);
}

void exhaust_fx_trigger_smoke(const vise_host_api_v1* host, std::uint64_t veh_lo, std::uint64_t veh_hi,
                              bool heavy_truck) {
    spawn_on_outlets(host, veh_lo, veh_hi, kFxSmoke, heavy_truck ? 1.45f : 0.85f, 0.05f);
}

}  // namespace mt::plugin
