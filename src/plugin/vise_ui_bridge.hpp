// VISE's ImGui UI draw bridge, taken with vise_core.dll's export
// vise_core_get_ui_bridge. Mirrors vise::core::ViseUiDrawBridge from VISE
// v0.5.2 core/include/vise/dx12_imgui_overlay.hpp (MIT, letilav0), which the
// public SDK doesn't ship. Fields are only ever appended; the copy's `size`
// says how many were filled. We use it for load_font / push_font / pop_font:
// a pushed font is also what the public vise_draw_api_v1 draw_text uses.
#pragma once

#include <cstddef>
#include <cstdint>

#include <vise.h>

namespace mt::plugin {

struct ViseUiBridge {
    std::uint32_t size = sizeof(ViseUiBridge);
    void* ctx = nullptr;

    int(VISE_CALL* begin_window)(void*, const char*, float, float, float, float, std::uint32_t) = nullptr;
    void(VISE_CALL* end_window)(void*) = nullptr;
    void(VISE_CALL* text)(void*, const char*) = nullptr;
    int(VISE_CALL* button)(void*, const char*) = nullptr;
    int(VISE_CALL* checkbox)(void*, const char*, int*) = nullptr;
    int(VISE_CALL* slider_float)(void*, const char*, float*, float, float) = nullptr;
    int(VISE_CALL* slider_int)(void*, const char*, int*, int, int) = nullptr;
    void(VISE_CALL* separator)(void*) = nullptr;
    void(VISE_CALL* same_line)(void*) = nullptr;
    void(VISE_CALL* push_style_color)(void*, std::uint32_t, float, float, float, float) = nullptr;
    void(VISE_CALL* pop_style_color)(void*, int) = nullptr;
    void(VISE_CALL* draw_rect)(void*, float, float, float, float, float, float, float, float, float) = nullptr;
    void(VISE_CALL* draw_text)(void*, float, float, const char*, float, float, float, float) = nullptr;
    void(VISE_CALL* draw_line)(void*, float, float, float, float, float, float, float, float, float) = nullptr;
    int(VISE_CALL* draw_image)(void*, const char*, float, float, float, float, float, float, float, float) = nullptr;
    std::uint32_t(VISE_CALL* load_font)(void* ctx, const char* path, float size_px) = nullptr;
    int(VISE_CALL* push_font)(void* ctx, std::uint32_t font_id) = nullptr;
    void(VISE_CALL* pop_font)(void* ctx) = nullptr;
};

// Bytes of the bridge we need filled (through pop_font).
inline constexpr std::size_t kUiBridgeNeeded = offsetof(ViseUiBridge, pop_font) + sizeof(ViseUiBridge::pop_font);

using GetUiBridgeFn = int(VISE_CALL*)(void* out_bridge, std::uint32_t bridge_size);

}  // namespace mt::plugin
