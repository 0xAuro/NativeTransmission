// Logging into vise.log through the VISE host, every line prefixed
// "[ManualTransmission]". Not for the physics thread's hot path.
#pragma once

#include <vise.h>

namespace mt::plugin {

void log_init(const vise_host_api_v1* host);

#if defined(_MSC_VER)
void logf(vise_log_level_t level, _Printf_format_string_ const char* fmt, ...);
#else
void logf(vise_log_level_t level, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
#endif

}  // namespace mt::plugin

#define MT_INFO(...) ::mt::plugin::logf(VISE_LOG_INFO, __VA_ARGS__)
#define MT_WARN(...) ::mt::plugin::logf(VISE_LOG_WARN, __VA_ARGS__)
#define MT_ERROR(...) ::mt::plugin::logf(VISE_LOG_ERROR, __VA_ARGS__)
#define MT_DEBUG(...) ::mt::plugin::logf(VISE_LOG_DEBUG, __VA_ARGS__)
