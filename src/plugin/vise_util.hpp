// Small helpers for talking to the VISE host, shared by the plugin's parts.
#pragma once

#include <vise.h>

#include <cstdint>
#include <string_view>

namespace mt::plugin {

constexpr vise_str_view_t sv(std::string_view s) {
    return {s.data(), s.size()};
}

// Calls a game native by hash with the arguments already in `c`. False when
// the call failed; on success `c.returns` holds `c.return_count` cells.
inline bool call_native(const vise_host_api_v1* host, std::uint64_t hash, vise_native_ctx_v1& c) {
    if (host == nullptr || host->invoke_native == nullptr) return false;
    c.size = sizeof(c);
    c.return_count = 0;
    return host->invoke_native(host->ctx, hash, &c) == VISE_OK;
}

}  // namespace mt::plugin
