// Pure DualShock 4 / DualSense USB & Bluetooth HID report parsing (no Windows / HID SDK).
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace mt::sony_hid_parse {

inline constexpr std::uint16_t kPadUp = 0x0001;
inline constexpr std::uint16_t kPadDown = 0x0002;
inline constexpr std::uint16_t kPadLeft = 0x0004;
inline constexpr std::uint16_t kPadRight = 0x0008;
inline constexpr std::uint16_t kPadLB = 0x0100;
inline constexpr std::uint16_t kPadRB = 0x0200;
inline constexpr std::uint16_t kPadA = 0x1000;
inline constexpr std::uint16_t kPadB = 0x2000;
inline constexpr std::uint16_t kPadX = 0x4000;
inline constexpr std::uint16_t kPadY = 0x8000;

enum class Kind : std::uint8_t { DualShock4, DualSense };

[[nodiscard]] std::optional<Kind> classify(std::uint16_t vendor, std::uint16_t product) noexcept;
[[nodiscard]] std::optional<std::pair<std::size_t, std::size_t>> offsets(Kind pad, std::uint8_t report_id,
                                                                         bool bluetooth) noexcept;
[[nodiscard]] std::optional<std::uint16_t> parse_report(Kind pad, const std::uint8_t* data, std::size_t len,
                                                        bool bluetooth) noexcept;

}  // namespace mt::sony_hid_parse
