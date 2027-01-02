// Pure x64 prologue / external-detour matcher for cooperative hook chaining.
// No Windows or VISE dependencies so mt_tests and clang-tidy cover it directly.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace mt {

enum class PrologueMatch : std::uint8_t { Mismatch, Exact, ChainedDetour };

namespace detail {

inline bool is_detour_pad_or_stock(std::span<const std::uint8_t> observed, std::span<const std::uint8_t> expected,
                                   std::size_t from, std::size_t to) noexcept {
    for (std::size_t i = from; i < to; ++i) {
        const std::uint8_t b = observed[i];
        if (b != 0x90u && b != 0xCCu && b != expected[i]) return false;
    }
    return true;
}

inline bool tail_matches(std::span<const std::uint8_t> observed, std::span<const std::uint8_t> expected,
                         std::size_t tail_off, std::size_t min_tail_bytes = 6u) noexcept {
    if (tail_off > expected.size() || (expected.size() - tail_off) < min_tail_bytes) return false;
    return std::memcmp(observed.data() + tail_off, expected.data() + tail_off, expected.size() - tail_off) == 0;
}

inline bool canonical_user_addr64(std::span<const std::uint8_t> bytes8) noexcept {
    if (bytes8.size() < 8u) return false;
    std::uint64_t addr = 0u;
    std::memcpy(&addr, bytes8.data(), sizeof(addr));
    return addr >= 0x10000ull && (addr >> 47u) == 0u;
}

}  // namespace detail

// Verifies `observed` against stock `expected` bytes at an inline-hook entry.
// Accepts either an exact match or an existing canonical x64 detour (5-byte E9,
// 6-byte RIP-relative FF 25 disp32, 14-byte FF 25 [rip+0] <u64>, or 12-byte
// 48 B8 <u64> FF E0) whose instruction-aligned trailing stock bytes still match.
//   near_tail_off: first stock byte past a 5-byte E9 (rounded up to insn boundary)
//   abs_tail_off:  first stock byte past a 14-byte abs jump (insn boundary)
//   mov_jmp_tail_off: optional boundary for a 12-byte 48 B8 <u64> FF E0 (0 = use abs_tail_off)
inline PrologueMatch match_prologue_or_detour(std::span<const std::uint8_t> observed,
                                              std::span<const std::uint8_t> expected, std::size_t near_tail_off,
                                              std::size_t abs_tail_off, std::size_t mov_jmp_tail_off = 0u) noexcept {
    if (expected.empty() || observed.size() < expected.size()) return PrologueMatch::Mismatch;
    if (std::memcmp(observed.data(), expected.data(), expected.size()) == 0) return PrologueMatch::Exact;

    // 1. 5-byte near relative jump: E9 <rel32>
    if (observed[0] == 0xE9u && near_tail_off >= 5u && detail::tail_matches(observed, expected, near_tail_off) &&
        detail::is_detour_pad_or_stock(observed, expected, 5u, near_tail_off)) {
        return PrologueMatch::ChainedDetour;
    }

    // 2. RIP-relative indirect jump: FF 25 <disp32> (either 6-byte slot or 14-byte inline addr)
    if (observed.size() >= 6u && observed[0] == 0xFFu && observed[1] == 0x25u) {
        std::uint32_t disp = 0u;
        std::memcpy(&disp, observed.data() + 2u, sizeof(disp));
        if (disp == 0u) {
            if (observed.size() >= 14u && abs_tail_off >= 14u &&
                detail::canonical_user_addr64(observed.subspan(6u, 8u)) &&
                detail::tail_matches(observed, expected, abs_tail_off) &&
                detail::is_detour_pad_or_stock(observed, expected, 14u, abs_tail_off)) {
                return PrologueMatch::ChainedDetour;
            }
        } else {
            const std::size_t tail = near_tail_off >= 6u ? near_tail_off : abs_tail_off;
            if (tail >= 6u && detail::tail_matches(observed, expected, tail) &&
                detail::is_detour_pad_or_stock(observed, expected, 6u, tail)) {
                return PrologueMatch::ChainedDetour;
            }
        }
    }

    // 3. 12-byte mov rax, <u64>; jmp rax: 48 B8 <u64> FF E0
    if (observed.size() >= 12u && observed[0] == 0x48u && observed[1] == 0xB8u && observed[10] == 0xFFu &&
        observed[11] == 0xE0u && detail::canonical_user_addr64(observed.subspan(2u, 8u))) {
        const std::size_t tail = mov_jmp_tail_off >= 12u ? mov_jmp_tail_off : abs_tail_off;
        if (tail >= 12u && detail::tail_matches(observed, expected, tail) &&
            detail::is_detour_pad_or_stock(observed, expected, 12u, tail)) {
            return PrologueMatch::ChainedDetour;
        }
    }

    return PrologueMatch::Mismatch;
}

// Checks whether a verified-build gearbox update entry (8-byte push prologue:
// 41 57 41 56 41 55 41 54) already holds a canonical E9 or 14-byte FF 25 detour
// that VISE v1.3.0+ EntryHook can chain over.
inline bool is_canonical_gearbox_detour(std::span<const std::uint8_t> observed,
                                        std::span<const std::uint8_t> expected8) noexcept {
    if (observed.size() < 14u || expected8.size() < 8u) return false;
    if (observed[0] == 0xE9u) {
        const bool pad_ok = observed[5] == 0x90u || observed[5] == 0xCCu || observed[5] == expected8[5];
        return pad_ok && observed[6] == expected8[6] && observed[7] == expected8[7];
    }
    if (observed[0] == 0xFFu && observed[1] == 0x25u && observed[2] == 0u && observed[3] == 0u && observed[4] == 0u &&
        observed[5] == 0u) {
        return detail::canonical_user_addr64(observed.subspan(6u, 8u));
    }
    return false;
}

}  // namespace mt
