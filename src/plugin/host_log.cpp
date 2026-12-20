#include "plugin/host_log.hpp"

#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace mt::plugin {
namespace {
const vise_host_api_v1* g_host = nullptr;
constexpr char kPrefix[] = "[NativeTransmission] ";
}  // namespace

void log_init(const vise_host_api_v1* host) { g_host = host; }

void logf(vise_log_level_t level, const char* fmt, ...) {
    if (g_host == nullptr || g_host->log == nullptr) return;
    char buf[1024];
    std::size_t n = sizeof(kPrefix) - 1;
    std::memcpy(buf, kPrefix, n);
    va_list args;
    va_start(args, fmt);
    const int written = std::vsnprintf(buf + n, sizeof(buf) - n, fmt, args);
    va_end(args);
    if (written > 0) n += static_cast<std::size_t>(written) < sizeof(buf) - n ? static_cast<std::size_t>(written)
                                                                               : sizeof(buf) - n - 1;
    g_host->log(g_host->ctx, level, vise_str_view_t{buf, n});
}

}  // namespace mt::plugin
