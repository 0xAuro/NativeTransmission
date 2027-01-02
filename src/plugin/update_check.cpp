#include "plugin/update_check.hpp"

#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "core/feature_alert.hpp"
#include "core/update_compat.hpp"
#include "plugin/host_log.hpp"
#include "plugin/plugin_state.hpp"
#include "plugin/vise_util.hpp"

namespace mt::plugin {
namespace {

constexpr wchar_t kRepoHost[] = L"github.com";
constexpr wchar_t kLatestReleasePath[] = L"/0xAuro/NativeTransmission/releases/latest";
constexpr std::string_view kExpectedTagPrefix = "https://github.com/0xAuro/NativeTransmission/releases/tag/";
constexpr wchar_t kRawHost[] = L"raw.githubusercontent.com";
constexpr wchar_t kViseCompatPath[] = L"/0xAuro/NativeTransmission/main/vise-compat.json";
constexpr int kTimeoutMs = 1800;
constexpr std::size_t kMaxCompatBytes = 4096;

struct WinHttpHandle {
    HINTERNET h = nullptr;
    ~WinHttpHandle() {
        if (h != nullptr) WinHttpCloseHandle(h);
    }
    WinHttpHandle(const WinHttpHandle&) = delete;
    WinHttpHandle& operator=(const WinHttpHandle&) = delete;
    explicit WinHttpHandle(HINTERNET handle) : h(handle) {}
};

// Mutex-coordinated cancellation token: closing the active HINTERNET request handle on
// shutdown unblocks any in-flight WinHttpSendRequest/WinHttpReceiveResponse immediately
// while guaranteeing each handle is closed strictly once.
struct HttpCancelToken {
    std::mutex mu;
    std::atomic<bool> cancelled{false};
    HINTERNET active_req = nullptr;

    bool is_cancelled() const noexcept { return cancelled.load(std::memory_order_acquire); }

    bool attach(HINTERNET h) {
        std::lock_guard lock(mu);
        if (cancelled.load(std::memory_order_acquire)) return false;
        active_req = h;
        return true;
    }

    bool detach(HINTERNET h) {
        std::lock_guard lock(mu);
        if (active_req == h) {
            active_req = nullptr;
            return true;
        }
        return false;
    }

    void cancel() {
        HINTERNET to_close = nullptr;
        {
            std::lock_guard lock(mu);
            cancelled.store(true, std::memory_order_release);
            to_close = active_req;
            active_req = nullptr;
        }
        if (to_close != nullptr) WinHttpCloseHandle(to_close);
    }

    void reset() {
        std::lock_guard lock(mu);
        cancelled.store(false, std::memory_order_release);
        active_req = nullptr;
    }
};

struct CancelableWinHttpHandle {
    HttpCancelToken& token;
    HINTERNET h = nullptr;

    CancelableWinHttpHandle(HttpCancelToken& tok, HINTERNET handle) : token(tok), h(handle) {
        if (h != nullptr && !token.attach(h)) {
            WinHttpCloseHandle(h);
            h = nullptr;
        }
    }
    ~CancelableWinHttpHandle() {
        if (h != nullptr && token.detach(h)) {
            WinHttpCloseHandle(h);
        }
    }
    CancelableWinHttpHandle(const CancelableWinHttpHandle&) = delete;
    CancelableWinHttpHandle& operator=(const CancelableWinHttpHandle&) = delete;
};

HttpCancelToken g_mod_http_cancel;
HttpCancelToken g_vise_http_cancel;
std::mutex g_worker_mu;
std::thread g_mod_worker;
std::thread g_vise_worker;

std::wstring wide_from_ascii(std::string_view s) {
    std::wstring out;
    out.reserve(s.size());
    for (char c : s) out.push_back(static_cast<wchar_t>(static_cast<unsigned char>(c)));
    return out;
}

HINTERNET open_winhttp_session() {
    const std::wstring agent = L"NativeTransmission/" + wide_from_ascii(MT_VERSION);
    HINTERNET session = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                                    WINHTTP_NO_PROXY_BYPASS, 0);
    if (session == nullptr) {
        session = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                              WINHTTP_NO_PROXY_BYPASS, 0);
    }
    if (session != nullptr) WinHttpSetTimeouts(session, kTimeoutMs, kTimeoutMs, kTimeoutMs, kTimeoutMs);
    return session;
}

std::optional<std::string> fetch_latest_redirect_location(HttpCancelToken& cancel) {
    if (cancel.is_cancelled()) return std::nullopt;
    WinHttpHandle session(open_winhttp_session());
    if (!session.h || cancel.is_cancelled()) return std::nullopt;
    WinHttpHandle conn(WinHttpConnect(session.h, kRepoHost, INTERNET_DEFAULT_HTTPS_PORT, 0));
    if (!conn.h || cancel.is_cancelled()) return std::nullopt;
    CancelableWinHttpHandle req(cancel,
                                WinHttpOpenRequest(conn.h, L"HEAD", kLatestReleasePath, nullptr, WINHTTP_NO_REFERER,
                                                   WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    if (!req.h || cancel.is_cancelled()) return std::nullopt;

    DWORD disable_redirects = WINHTTP_DISABLE_REDIRECTS;
    if (!WinHttpSetOption(req.h, WINHTTP_OPTION_DISABLE_FEATURE, &disable_redirects, sizeof(disable_redirects)))
        return std::nullopt;
    if (cancel.is_cancelled()) return std::nullopt;
    if (!WinHttpSendRequest(req.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0))
        return std::nullopt;
    if (cancel.is_cancelled()) return std::nullopt;
    if (!WinHttpReceiveResponse(req.h, nullptr)) return std::nullopt;

    DWORD status_code = 0;
    DWORD status_len = sizeof(status_code);
    if (!WinHttpQueryHeaders(req.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                             &status_code, &status_len, WINHTTP_NO_HEADER_INDEX) ||
        status_code < 301 || status_code > 308) {
        return std::nullopt;
    }

    wchar_t buf[512]{};
    DWORD bytes = sizeof(buf);
    if (!WinHttpQueryHeaders(req.h, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX, buf, &bytes,
                             WINHTTP_NO_HEADER_INDEX))
        return std::nullopt;
    const std::size_t chars = std::min<std::size_t>(bytes / sizeof(wchar_t), std::size(buf));
    std::string out;
    out.reserve(chars);
    for (std::size_t i = 0; i < chars; ++i) {
        if (buf[i] == L'\0') break;
        out.push_back(buf[i] < 128 ? static_cast<char>(buf[i]) : '?');
    }
    if (!out.starts_with(kExpectedTagPrefix)) return std::nullopt;
    return out;
}

std::optional<std::pair<std::string, std::string>> fetch_remote_vise_compat(HttpCancelToken& cancel) {
    if (cancel.is_cancelled()) return std::nullopt;
    WinHttpHandle session(open_winhttp_session());
    if (!session.h || cancel.is_cancelled()) return std::nullopt;
    WinHttpHandle conn(WinHttpConnect(session.h, kRawHost, INTERNET_DEFAULT_HTTPS_PORT, 0));
    if (!conn.h || cancel.is_cancelled()) return std::nullopt;
    CancelableWinHttpHandle req(cancel, WinHttpOpenRequest(conn.h, L"GET", kViseCompatPath, nullptr, WINHTTP_NO_REFERER,
                                                           WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    if (!req.h || cancel.is_cancelled()) return std::nullopt;

    if (!WinHttpSendRequest(req.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0))
        return std::nullopt;
    if (cancel.is_cancelled()) return std::nullopt;
    if (!WinHttpReceiveResponse(req.h, nullptr)) return std::nullopt;

    DWORD status_code = 0;
    DWORD status_len = sizeof(status_code);
    if (!WinHttpQueryHeaders(req.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                             &status_code, &status_len, WINHTTP_NO_HEADER_INDEX) ||
        status_code != 200)
        return std::nullopt;

    std::string body;
    char chunk[1024];
    while (body.size() < kMaxCompatBytes && !cancel.is_cancelled()) {
        const DWORD to_read = static_cast<DWORD>(std::min(sizeof(chunk), kMaxCompatBytes - body.size()));
        DWORD read = 0;
        if (!WinHttpReadData(req.h, chunk, to_read, &read) || read == 0) break;
        body.append(chunk, read);
    }
    if (cancel.is_cancelled()) return std::nullopt;
    return parse_vise_compat_json(body);
}

// ---- Cross-mod VISE warning dedup & requester tracking (shared with NFP & NQ) ----

struct ViseRequester {
    const wchar_t* short_id;
    const char* label;
};
constexpr ViseRequester kRequesters[] = {
    {L"NFP", "NativeFirstPerson"},
    {L"NQ", "NativeQuit"},
    {L"NT", "NativeTransmission"},
};

std::atomic<HANDLE> g_req_handle{nullptr};
std::atomic<HANDLE> g_claim_handle{nullptr};

void register_vise_requester() {
    if (g_req_handle.load(std::memory_order_relaxed) != nullptr) return;
    const std::wstring name = L"Local\\0xAuro_VISE_Req_NT_" + std::to_wstring(GetCurrentProcessId());
    HANDLE h = CreateEventW(nullptr, TRUE, FALSE, name.c_str());
    if (h != nullptr) {
        HANDLE expected = nullptr;
        if (!g_req_handle.compare_exchange_strong(expected, h, std::memory_order_relaxed)) CloseHandle(h);
    }
}

bool claim_vise_warning_once() {
    const std::wstring name = L"Local\\0xAuro_VISE_Outdated_Warned_" + std::to_wstring(GetCurrentProcessId());
    HANDLE h = CreateEventW(nullptr, TRUE, FALSE, name.c_str());
    if (h == nullptr) return true;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(h);
        return false;
    }
    HANDLE expected = nullptr;
    if (!g_claim_handle.compare_exchange_strong(expected, h, std::memory_order_relaxed)) CloseHandle(h);
    return true;
}

std::string vise_requesters_line() {
    static std::uint64_t cached_ms = 0;
    static std::string cached_line;
    const std::uint64_t now = GetTickCount64();
    if (!cached_line.empty() && now >= cached_ms && (now - cached_ms) < 1000u) {
        return cached_line;
    }
    const std::wstring pid = std::to_wstring(GetCurrentProcessId());
    std::string out = "Requested by: ";
    bool any = false;
    for (const auto& r : kRequesters) {
        const std::wstring name = std::wstring(L"Local\\0xAuro_VISE_Req_") + r.short_id + L"_" + pid;
        HANDLE h = OpenEventW(SYNCHRONIZE, FALSE, name.c_str());
        if (h != nullptr) {
            CloseHandle(h);
            if (any) out += ", ";
            out += r.label;
            any = true;
        }
    }
    if (!any) out += "NativeTransmission";
    cached_line = out;
    cached_ms = now;
    return cached_line;
}

// ---- Shared cross-mod ToastBoard (exact ABI match with NQ & NFP) ------------

constexpr float kFeatureGraceS = 1.5f;
constexpr std::uint64_t kToastModId = 3;  // 1 = NQ, 2 = NFP, 3 = NT

struct ToastBoardHandle {
    HANDLE mutex = nullptr;
    HANDLE mapping = nullptr;
    ToastBoard* board = nullptr;
    bool initialized = false;
};

std::mutex g_board_init_mu;
ToastBoardHandle g_board_handle;

ToastBoardHandle* toast_board() {
    std::lock_guard<std::mutex> lock(g_board_init_mu);
    if (!g_board_handle.initialized) {
        g_board_handle.initialized = true;
        const std::wstring pid = std::to_wstring(GetCurrentProcessId());
        const std::wstring lock_name = L"Local\\AuroViseToastBoardLock_" + pid;
        g_board_handle.mutex = CreateMutexW(nullptr, FALSE, lock_name.c_str());
        if (g_board_handle.mutex) {
            const std::wstring map_name = L"Local\\AuroViseToastBoard_" + pid;
            g_board_handle.mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                                        static_cast<DWORD>(sizeof(ToastBoard)), map_name.c_str());
            if (!g_board_handle.mapping) {
                CloseHandle(g_board_handle.mutex);
                g_board_handle.mutex = nullptr;
            } else {
                g_board_handle.board = static_cast<ToastBoard*>(
                    MapViewOfFile(g_board_handle.mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(ToastBoard)));
                if (!g_board_handle.board) {
                    CloseHandle(g_board_handle.mapping);
                    CloseHandle(g_board_handle.mutex);
                    g_board_handle.mapping = nullptr;
                    g_board_handle.mutex = nullptr;
                }
            }
        }
    }
    return g_board_handle.board != nullptr ? &g_board_handle : nullptr;
}

void toast_board_shutdown() {
    std::lock_guard<std::mutex> lock(g_board_init_mu);
    if (g_board_handle.board != nullptr) {
        UnmapViewOfFile(g_board_handle.board);
        g_board_handle.board = nullptr;
    }
    if (g_board_handle.mapping != nullptr) {
        CloseHandle(g_board_handle.mapping);
        g_board_handle.mapping = nullptr;
    }
    if (g_board_handle.mutex != nullptr) {
        CloseHandle(g_board_handle.mutex);
        g_board_handle.mutex = nullptr;
    }
    g_board_handle.initialized = false;
}

template <typename Fn>
auto with_toast_board(DWORD wait_ms, Fn&& fn)
    -> std::optional<decltype(fn(std::declval<ToastBoard&>(), std::uint64_t{}))> {
    ToastBoardHandle* h = toast_board();
    if (!h) return std::nullopt;
    const DWORD wait = WaitForSingleObject(h->mutex, wait_ms);
    if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED) return std::nullopt;
    if (h->board->version > 1u) {
        ReleaseMutex(h->mutex);
        return std::nullopt;
    }
    const std::uint64_t now_ms = GetTickCount64();
    toast_board_expire_stale(*h->board, now_ms);
    auto res = fn(*h->board, now_ms);
    ReleaseMutex(h->mutex);
    return res;
}

bool board_try_acquire(std::uint64_t owner_key, std::uint32_t priority, float initial_height) {
    auto ok = with_toast_board(0u, [&](ToastBoard& board, std::uint64_t now_ms) -> bool {
        return toast_board_try_acquire(board, now_ms, owner_key, priority, initial_height);
    });
    return ok.value_or(false);
}

std::optional<float> board_update_and_target_y(std::uint64_t owner_key, float height_px, float base_y, float gap_px) {
    return with_toast_board(0u, [&](ToastBoard& board, std::uint64_t now_ms) -> float {
        return toast_board_target_y(board, now_ms, owner_key, height_px, base_y, gap_px);
    });
}

void board_release(std::uint64_t owner_key) {
    (void)with_toast_board(25u, [&](ToastBoard& board, std::uint64_t) -> int {
        toast_board_release(board, owner_key);
        return 0;
    });
}

std::mutex g_notice_mu;
std::optional<UpdateNotice> g_pending_mod;
std::optional<UpdateNotice> g_pending_vise;
std::filesystem::path g_feature_state_path;
std::deque<const FeatureAnnouncement*> g_feature_queue;
std::vector<std::string> g_pending_seen_ids;
std::atomic<bool> g_has_mod{false};
std::atomic<bool> g_has_vise{false};
std::atomic<bool> g_has_feature{false};
std::atomic<bool> g_has_pending_seen{false};
std::atomic<bool> g_shutdown{false};
std::optional<std::chrono::steady_clock::time_point> g_hud_first_seen;
vise_handle_t g_seen_tick{};

void flush_pending_feature_seen() {
    if (!g_has_pending_seen.exchange(false, std::memory_order_acq_rel)) return;
    std::filesystem::path state_path;
    std::vector<std::string> ids;
    {
        std::lock_guard lock(g_notice_mu);
        state_path = g_feature_state_path;
        ids.swap(g_pending_seen_ids);
    }
    if (state_path.empty()) return;
    for (const auto& id : ids) {
        if (!record_feature_seen(state_path, id)) {
            MT_WARN("failed to write seen feature state");
        }
    }
}

void VISE_CALL seen_flush_tick(void* /*user*/, double /*dt*/) {
    flush_pending_feature_seen();
}

struct ToastSlot {
    std::chrono::steady_clock::time_point started{};
    std::chrono::steady_clock::time_point last_frame{};
    std::uint64_t owner_key = 0;
    std::optional<float> smooth_y;

    ~ToastSlot() {
        if (owner_key != 0) board_release(owner_key);
    }
    ToastSlot(const ToastSlot&) = delete;
    ToastSlot& operator=(const ToastSlot&) = delete;
    ToastSlot() = default;
    ToastSlot(ToastSlot&& o) noexcept
        : started(o.started), last_frame(o.last_frame), owner_key(o.owner_key), smooth_y(o.smooth_y) {
        o.owner_key = 0;
    }
    ToastSlot& operator=(ToastSlot&& o) noexcept {
        if (this != &o) {
            if (owner_key != 0) board_release(owner_key);
            started = o.started;
            last_frame = o.last_frame;
            owner_key = o.owner_key;
            smooth_y = o.smooth_y;
            o.owner_key = 0;
        }
        return *this;
    }

    static std::optional<ToastSlot> try_acquire(std::uint64_t key, std::uint32_t priority, float initial_h) {
        if (!board_try_acquire(key, priority, initial_h)) return std::nullopt;
        ToastSlot ts;
        const auto now = std::chrono::steady_clock::now();
        ts.started = now;
        ts.last_frame = now;
        ts.owner_key = key;
        return ts;
    }

    float advance_y(float card_h, float base_y, float gap_px) {
        const auto polled = board_update_and_target_y(owner_key, card_h, base_y, gap_px);
        const float target_y = polled.value_or(smooth_y.value_or(base_y));
        const auto now = std::chrono::steady_clock::now();
        const float dt = std::min(std::chrono::duration<float>(now - last_frame).count(), 0.1f);
        last_frame = now;
        float y = target_y;
        if (smooth_y) {
            const float k = 1.0f - std::exp(-14.0f * dt);
            const float next = *smooth_y + (target_y - *smooth_y) * k;
            y = std::fabs(target_y - next) < 0.5f ? target_y : next;
        }
        smooth_y = y;
        return y;
    }
};

std::mutex g_toast_mu;
std::optional<ToastSlot> g_mod_toast;
std::optional<ToastSlot> g_vise_toast;
std::optional<ToastSlot> g_feature_toast;
vise_handle_t g_toast_hud{};

std::vector<std::filesystem::path> vise_manifest_candidates(const std::wstring& ini_path,
                                                            const ViseHostInfoSnapshot* host_info) {
    namespace fs = std::filesystem;
    const fs::path plugin_dir = ini_path.empty() ? fs::path{} : fs::path(ini_path).parent_path();
    std::vector<fs::path> out;
    for (const auto& root : vise_root_candidates(plugin_dir, host_info)) {
        out.push_back(root / L"vise-bundle.json");
    }
    return out;
}

// ---- Crisp toast rendering matching NativeFirstPerson & NativeQuit ----------

void measure_px(const vise_draw_api_v1* d, std::string_view text, float px, int32_t font, float fallback_scale,
                float& out_w, float& out_h) {
    out_w = 0.0f;
    out_h = 0.0f;
    if (d->size >= offsetof(vise_draw_api_v1, measure_text_px) + sizeof(d->measure_text_px) &&
        d->measure_text_px != nullptr) {
        d->measure_text_px(d->ctx, sv(text), px, font, &out_w, &out_h);
        out_w = std::max(out_w, 0.0f);
        out_h = std::max(out_h, px);
        return;
    }
    if (d->measure_text != nullptr) {
        d->measure_text(d->ctx, sv(text), fallback_scale, &out_w, &out_h);
        out_w = std::max(out_w, 0.0f) * 1.18f;
        out_h = std::max(out_h, 14.0f * fallback_scale);
    }
}

void draw_crisp(const vise_draw_api_v1* d, float x, float y, std::string_view text, float px, int32_t font, float r,
                float g, float b, float a, int32_t align) {
    if (d->size >= offsetof(vise_draw_api_v1, draw_text_px) + sizeof(d->draw_text_px) && d->draw_text_px != nullptr) {
        d->draw_text_px(d->ctx, x, y, sv(text), px, font, r, g, b, a, align);
        return;
    }
    if (d->draw_text != nullptr) {
        d->draw_text(d->ctx, x, y, sv(text), px / 18.0f, r, g, b, a, align);
    }
}

void draw_toast_card(const vise_draw_api_v1* d, const UpdateNotice& notice, float elapsed_s, float total_s,
                     std::optional<ToastSlot>& toast_slot) {
    const float alpha = toast_alpha(elapsed_s, total_s);
    if (alpha <= 0.001f) return;

    const float s = std::clamp(d->viewport_height / 1080.0f, 0.75f, 2.0f);
    std::string_view title;
    std::string line1;
    std::string_view line2;
    std::optional<std::string> line3;
    float ar = 0.55f, ag = 0.36f, ab = 0.96f;

    switch (notice.kind) {
        case NoticeKind::ModUpdate:
            title = "NativeTransmission Update";
            line1 = "v" + notice.target + " available (installed: v" + notice.current + ")";
            line2 = "Download the latest release on GitHub";
            break;
        case NoticeKind::ViseRequired:
            title = "VISE Update Required";
            line1 = "Installed VISE v" + notice.current + " is below minimum v" + notice.target;
            line2 = "Update VISE to avoid bugs (warn_outdated_vise = false hides)";
            line3 = vise_requesters_line();
            ar = 0.96f;
            ag = 0.42f;
            ab = 0.24f;
            break;
        case NoticeKind::ViseRecommended:
            title = "VISE Update Recommended";
            line1 = "Installed VISE v" + notice.current + " (recommended: v" + notice.target + ")";
            line2 = "Update VISE for new features & fixes (warn_outdated_vise = false hides)";
            line3 = vise_requesters_line();
            ar = 0.96f;
            ag = 0.68f;
            ab = 0.22f;
            break;
        case NoticeKind::FeatureAlert:
            title = notice.title;
            line1 = notice.current;
            line2 = notice.target;
            ar = 0.22f;
            ag = 0.78f;
            ab = 0.88f;
            break;
    }

    const int rem_s = std::max(1, static_cast<int>(std::ceil(total_s - elapsed_s)));
    char timer_buf[48];
    std::snprintf(timer_buf, sizeof(timer_buf), "(hiding alert in %ds)", rem_s);
    const std::string_view timer_text(timer_buf);

    const float title_px = 19.5f * s;
    const float timer_px = 14.5f * s;
    const float body_px = 17.0f * s;
    const float sub_px = 15.0f * s;

    float tw = 0, th = 0, tmw = 0, tmh = 0, l1w = 0, l1h = 0, l2w = 0, l2h = 0, l3w = 0, l3h = 0;
    measure_px(d, title, title_px, VISE_TEXT_WEIGHT_BOLD, 1.08f * s, tw, th);
    measure_px(d, "(hiding alert in 15s)", timer_px, VISE_TEXT_WEIGHT_REGULAR, 0.84f * s, tmw, tmh);
    measure_px(d, line1, body_px, VISE_TEXT_WEIGHT_REGULAR, 0.94f * s, l1w, l1h);
    measure_px(d, line2, sub_px, VISE_TEXT_WEIGHT_REGULAR, 0.84f * s, l2w, l2h);
    if (line3) measure_px(d, *line3, 13.5f * s, VISE_TEXT_WEIGHT_REGULAR, 0.78f * s, l3w, l3h);

    const float accent_w = 4.0f * s;
    const float pad_x = 18.0f * s;
    const float pad_y = 12.0f * s;
    const float gap = 5.0f * s;
    const float header_w = tw + 24.0f * s + tmw;
    const float text_w = std::max({header_w, l1w, l2w, l3w});
    const float card_w = std::min(accent_w + pad_x * 2.0f + text_w, d->viewport_width * 0.62f);
    const float extra_h = line3 ? (gap * 0.7f + l3h) : 0.0f;
    const float card_h = pad_y * 2.0f + th + gap + l1h + gap * 0.7f + l2h + extra_h;

    const float base_y = std::max(d->viewport_height * 0.34f, 24.0f * s);
    const float x = 28.0f * s;
    float y = base_y;
    {
        std::lock_guard lock(g_toast_mu);
        if (toast_slot) y = toast_slot->advance_y(card_h, base_y, kToastGapPx * s);
    }
    const float rounding = 8.0f * s;

    d->draw_rect(d->ctx, x, y, card_w, card_h, 0.07f, 0.08f, 0.11f, 0.88f * alpha, rounding);
    if (d->size >= offsetof(vise_draw_api_v1, draw_rect_outline) + sizeof(d->draw_rect_outline) &&
        d->draw_rect_outline != nullptr) {
        d->draw_rect_outline(d->ctx, x, y, card_w, card_h, 1.0f, 1.0f, 1.0f, 0.14f * alpha, rounding, 1.0f * s);
    }
    d->draw_rect(d->ctx, x, y, accent_w, card_h, ar, ag, ab, 0.95f * alpha, 2.0f * s);

    const float tx = x + accent_w + pad_x;
    float ty = y + pad_y;
    draw_crisp(d, tx, ty, title, title_px, VISE_TEXT_WEIGHT_BOLD, 0.98f, 0.98f, 1.0f, alpha, VISE_TEXT_ALIGN_LEFT);
    draw_crisp(d, x + card_w - pad_x, ty + 2.0f * s, timer_text, timer_px, VISE_TEXT_WEIGHT_REGULAR, 0.66f, 0.73f,
               0.84f, 0.90f * alpha, VISE_TEXT_ALIGN_RIGHT);
    ty += th + gap;
    draw_crisp(d, tx, ty, line1, body_px, VISE_TEXT_WEIGHT_REGULAR, 0.86f, 0.89f, 0.94f, alpha, VISE_TEXT_ALIGN_LEFT);
    ty += l1h + gap * 0.7f;
    draw_crisp(d, tx, ty, line2, sub_px, VISE_TEXT_WEIGHT_REGULAR, 0.66f, 0.73f, 0.84f, 0.92f * alpha,
               VISE_TEXT_ALIGN_LEFT);
    if (line3) {
        ty += l2h + gap * 0.7f;
        draw_crisp(d, tx, ty, *line3, 13.5f * s, VISE_TEXT_WEIGHT_REGULAR, 0.88f, 0.76f, 0.52f, 0.88f * alpha,
                   VISE_TEXT_ALIGN_LEFT);
    }
}

void tick_and_draw(const vise_draw_api_v1* d, std::atomic<bool>& has_flag, std::optional<UpdateNotice>& pending_slot,
                   std::optional<ToastSlot>& toast_slot, std::uint64_t owner_key, std::uint32_t priority) {
    if (!has_flag.load(std::memory_order_acquire)) return;
    std::optional<UpdateNotice> notice;
    {
        std::lock_guard lock(g_notice_mu);
        notice = pending_slot;
    }
    if (!notice) return;

    const float s = std::clamp(d->viewport_height / 1080.0f, 0.75f, 2.0f);
    const float initial_h = (priority == kToastPrioVise) ? (102.0f * s) : (85.0f * s);
    float elapsed_s = 0.0f;
    {
        std::lock_guard lock(g_toast_mu);
        if (!toast_slot) {
            toast_slot = ToastSlot::try_acquire(owner_key, priority, initial_h);
            if (!toast_slot) return;  // All 4 cross-mod toast slots occupied; defer.
        }
        elapsed_s = std::chrono::duration<float>(std::chrono::steady_clock::now() - toast_slot->started).count();
    }
    if (elapsed_s >= kToastTotalS) {
        {
            std::lock_guard lock(g_notice_mu);
            pending_slot.reset();
            has_flag.store(false, std::memory_order_release);
        }
        {
            std::lock_guard lock(g_toast_mu);
            toast_slot.reset();
        }
        return;
    }
    draw_toast_card(d, *notice, elapsed_s, kToastTotalS, toast_slot);
}

void tick_and_draw_feature(const vise_draw_api_v1* d) {
    if (!g_has_feature.load(std::memory_order_acquire)) return;
    {
        std::lock_guard lock(g_toast_mu);
        if (!g_hud_first_seen) g_hud_first_seen = std::chrono::steady_clock::now();
        const float hud_age =
            std::chrono::duration<float>(std::chrono::steady_clock::now() - *g_hud_first_seen).count();
        if (hud_age < kFeatureGraceS) return;
    }
    const FeatureAnnouncement* front = nullptr;
    std::filesystem::path state_path;
    {
        std::lock_guard lock(g_notice_mu);
        if (g_feature_queue.empty()) {
            g_has_feature.store(false, std::memory_order_release);
            return;
        }
        front = g_feature_queue.front();
        state_path = g_feature_state_path;
    }
    if (front == nullptr) return;

    const float s = std::clamp(d->viewport_height / 1080.0f, 0.75f, 2.0f);
    float elapsed_s = 0.0f;
    bool first_show = false;
    {
        std::lock_guard lock(g_toast_mu);
        first_show = !g_feature_toast.has_value();
        if (first_show) {
            g_feature_toast = ToastSlot::try_acquire((kToastModId << 32) | 2u, kToastPrioFeature, 85.0f * s);
            if (!g_feature_toast) return;  // All 4 cross-mod toast slots occupied; defer.
        }
        elapsed_s = std::chrono::duration<float>(std::chrono::steady_clock::now() - g_feature_toast->started).count();
    }
    if (first_show && !state_path.empty()) {
        std::lock_guard lock(g_notice_mu);
        g_pending_seen_ids.emplace_back(front->id);
        g_has_pending_seen.store(true, std::memory_order_release);
    }
    if (elapsed_s >= kFeatureToastTotalS) {
        {
            std::lock_guard lock(g_notice_mu);
            if (!g_feature_queue.empty()) g_feature_queue.pop_front();
            g_has_feature.store(!g_feature_queue.empty(), std::memory_order_release);
        }
        {
            std::lock_guard lock(g_toast_mu);
            g_feature_toast.reset();
        }
        return;
    }

    UpdateNotice notice{
        NoticeKind::FeatureAlert,
        std::string(front->line1),
        std::string(front->line2),
        std::string(front->title),
    };
    draw_toast_card(d, notice, elapsed_s, kFeatureToastTotalS, g_feature_toast);
}

void VISE_CALL draw_toasts(void* /*user*/, const vise_draw_api_v1* d) {
    if (!g_has_vise.load(std::memory_order_acquire) && !g_has_mod.load(std::memory_order_acquire) &&
        !g_has_feature.load(std::memory_order_acquire)) {
        return;
    }
    constexpr std::size_t kToastDrawNeeded =
        offsetof(vise_draw_api_v1, draw_rect) + sizeof(vise_draw_api_v1::draw_rect);
    if (d == nullptr || d->size < kToastDrawNeeded || d->draw_rect == nullptr || d->viewport_width <= 0.0f ||
        d->viewport_height <= 0.0f) {
        return;
    }
    {
        std::lock_guard lock(g_toast_mu);
        if (!g_hud_first_seen) g_hud_first_seen = std::chrono::steady_clock::now();
    }
    tick_and_draw(d, g_has_vise, g_pending_vise, g_vise_toast, (kToastModId << 32) | 0u, kToastPrioVise);
    tick_and_draw(d, g_has_mod, g_pending_mod, g_mod_toast, (kToastModId << 32) | 1u, kToastPrioMod);
    tick_and_draw_feature(d);
}

}  // namespace

void join_update_workers() {
    g_mod_http_cancel.cancel();
    g_vise_http_cancel.cancel();
    std::thread mod_t;
    std::thread vise_t;
    {
        std::lock_guard lock(g_worker_mu);
        mod_t = std::move(g_mod_worker);
        vise_t = std::move(g_vise_worker);
    }
    if (mod_t.joinable()) mod_t.join();
    if (vise_t.joinable()) vise_t.join();
}

void update_check_start(const vise_host_api_v1* host, bool overlay_draw, const std::wstring& ini_path) {
    join_update_workers();
    g_mod_http_cancel.reset();
    g_vise_http_cancel.reset();
    g_shutdown.store(false, std::memory_order_release);
    {
        std::lock_guard lock(g_toast_mu);
        g_hud_first_seen.reset();
    }
    if (overlay_draw && host->register_hud != nullptr && !vise_handle_valid(g_toast_hud)) {
        if (host->register_hud(host->ctx, &draw_toasts, nullptr, &g_toast_hud) != VISE_OK) g_toast_hud = {};
    }

    if (!ini_path.empty()) {
        const std::filesystem::path plugin_dir = std::filesystem::path(ini_path).parent_path();
        const std::filesystem::path state_path = feature_alert_state_path(plugin_dir);
        auto unseen = prepare_feature_alert_queue(state_path, registered_feature_alerts());
        if (!unseen.empty()) {
            std::string ids;
            for (std::size_t i = 0; i < unseen.size(); ++i) {
                if (i > 0) ids += ", ";
                ids += unseen[i]->id;
            }
            MT_INFO("queued %zu one-time feature alert(s): %s", unseen.size(), ids.c_str());
            std::lock_guard lock(g_notice_mu);
            g_feature_state_path = state_path;
            g_feature_queue = std::move(unseen);
            g_has_feature.store(true, std::memory_order_release);
            if (!vise_handle_valid(g_seen_tick) && host != nullptr && host->register_tick != nullptr) {
                if (host->register_tick(host->ctx, &seen_flush_tick, nullptr, &g_seen_tick) != VISE_OK) {
                    g_seen_tick = {};
                }
            }
        }
    }

    const Config c = config();
    if (c.check_updates) {
        std::lock_guard lock(g_worker_mu);
        g_mod_worker = std::thread([] {
            const auto loc = fetch_latest_redirect_location(g_mod_http_cancel);
            if (g_shutdown.load(std::memory_order_acquire)) return;
            if (!loc) {
                MT_INFO("update check skipped (offline or unavailable)");
                return;
            }
            const auto latest = version_from_redirect_location(*loc);
            if (!latest) {
                MT_INFO("update check returned no release tag");
                return;
            }
            if (is_newer_version(*latest, MT_VERSION)) {
                MT_INFO("update available: v%s (installed: v%s)", latest->c_str(), MT_VERSION);
                std::lock_guard notice_lock(g_notice_mu);
                g_pending_mod = UpdateNotice{NoticeKind::ModUpdate, MT_VERSION, *latest};
                g_has_mod.store(true, std::memory_order_release);
            } else {
                MT_INFO("up to date (v%s, latest v%s)", MT_VERSION, latest->c_str());
            }
        });
    } else {
        MT_INFO("update check disabled (check_updates = false)");
    }

    if (c.warn_outdated_vise) {
        const auto host_info = query_vise_host_info(host);
        std::optional<std::string> installed;
        if (host_info && !host_info->version.empty() && parse_semver(host_info->version).has_value()) {
            installed = host_info->version;
        }
        if (!installed) {
            for (const auto& p : vise_manifest_candidates(ini_path, host_info ? &*host_info : nullptr)) {
                if (const auto text = read_text_file(p.wstring())) {
                    if (auto v = extract_json_string(*text, "version")) {
                        installed = std::move(*v);
                        break;
                    }
                }
            }
        }
        if (!installed) {
            MT_INFO("vise-bundle.json not found; skipping VISE version check");
            return;
        }
        std::lock_guard lock(g_worker_mu);
        g_vise_worker = std::thread([installed = std::move(*installed)] {
            std::string min_v(kFallbackMinViseVersion);
            std::string rec_v(kFallbackRecViseVersion);
            const char* source = "fallback";
            if (auto remote = fetch_remote_vise_compat(g_vise_http_cancel)) {
                min_v = std::move(remote->first);
                rec_v = std::move(remote->second);
                source = "remote";
            }
            if (g_shutdown.load(std::memory_order_acquire)) return;
            if (auto notice = evaluate_vise_compat(installed, min_v, rec_v)) {
                register_vise_requester();
                if (claim_vise_warning_once()) {
                    MT_WARN("installed VISE v%s is below %s v%s (%s: min v%s, rec v%s)", installed.c_str(),
                            notice->kind == NoticeKind::ViseRequired ? "minimum" : "recommended",
                            notice->target.c_str(), source, min_v.c_str(), rec_v.c_str());
                    std::lock_guard notice_lock(g_notice_mu);
                    g_pending_vise = std::move(*notice);
                    g_has_vise.store(true, std::memory_order_release);
                } else {
                    MT_INFO("VISE update alert already claimed by another 0xAuro plugin");
                }
            } else {
                MT_INFO("installed VISE v%s meets %s pins (min v%s, rec v%s)", installed.c_str(), source, min_v.c_str(),
                        rec_v.c_str());
            }
        });
    } else {
        MT_INFO("VISE version warning disabled (warn_outdated_vise = false)");
    }
}

void update_check_shutdown(const vise_host_api_v1* host) {
    g_shutdown.store(true, std::memory_order_release);
    join_update_workers();
    if (vise_handle_valid(g_seen_tick) && host != nullptr && host->unregister_tick != nullptr) {
        host->unregister_tick(host->ctx, g_seen_tick);
    }
    g_seen_tick = {};
    flush_pending_feature_seen();
    if (vise_handle_valid(g_toast_hud) && host != nullptr && host->unregister_hud != nullptr) {
        host->unregister_hud(host->ctx, g_toast_hud);
    }
    g_toast_hud = {};
    {
        std::lock_guard lock(g_toast_mu);
        g_mod_toast.reset();
        g_vise_toast.reset();
        g_feature_toast.reset();
    }
    {
        std::lock_guard lock(g_notice_mu);
        g_pending_mod.reset();
        g_pending_vise.reset();
        g_feature_queue.clear();
        g_pending_seen_ids.clear();
        g_feature_state_path.clear();
        g_has_mod.store(false, std::memory_order_release);
        g_has_vise.store(false, std::memory_order_release);
        g_has_feature.store(false, std::memory_order_release);
        g_has_pending_seen.store(false, std::memory_order_release);
    }
    toast_board_shutdown();
    if (HANDLE h = g_req_handle.exchange(nullptr, std::memory_order_relaxed)) CloseHandle(h);
    if (HANDLE h = g_claim_handle.exchange(nullptr, std::memory_order_relaxed)) CloseHandle(h);
}

}  // namespace mt::plugin
