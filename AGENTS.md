# NativeTransmission Agent Guidelines

## Architecture Invariants
- **Pure Core (`src/core/`)**: Pure C++20 logic only. No Windows headers (`<windows.h>`), no VISE SDK headers, no `std::wstring`, no game memory reads, no WinHTTP/HID/SDL/GameInput calls. Key modules include `pad_router`, `pedal_routing`, `sony_hid_parse`, `pause_menu_logic`, `game_profile`, `config`, `gear_logic`, `shift_input`, `drivetrain_assist`, `exhaust_logic`, `telemetry_logic`, `vehicle_filter`, `hud`, `keyboard`, `pad`, `player_detect`, `feature_alert`, `game_text`, and `update_compat`. Everything in `src/core/` compiles and runs natively on both Windows (MSVC) and Linux (GCC/Clang) and is covered by `mt_tests` (doctest) and sanitizers.
- **Thin Plugin Shell (`src/plugin/`)**: Windows x64 VISE `.asi` plugin, inline/mid-function hooks, HUD rendering, pause menu UI, and input interception. Keep business logic in `src/core/` so it stays unit-testable and sanitizer-checked.
- **Hot-Path Discipline**: Never perform heap allocations, mutex locks, or disk/network I/O inside gameplay hooks (`gearbox_hook.cpp`, `mid_hooks.cpp`, input hooks) or per-frame simulation ticks. Use lock-free atomics and fixed-size value types (`src/core/shared_state.hpp`).

## VISE Natives & SDK Grounding
- **Never guess natives or host ABI details:** Do not invent or recall native hashes, parameter counts/types, return types, or VISE host struct layouts/callbacks from memory. Always verify them against the authoritative VISE sources before implementing features or debugging gameplay, vehicle, input, or UI bugs:
  - Searchable natives browser: `https://vise.website/#natives`
  - Machine-readable native map (`hash`, `NAMESPACE::NAME`, binary-verified `rva`): `https://raw.githubusercontent.com/letilav0/VISE/main/profiles/natives.1.0.2.1.json` (or the latest `natives.*.json` in `letilav0/VISE/profiles/`)
  - Typed C++ native signatures (exact arg/return types): `https://raw.githubusercontent.com/letilav0/VISE/main/sdk/include/vise_natives.hpp`
  - Build profile (symbols, offsets, globals): `https://raw.githubusercontent.com/letilav0/VISE/main/profiles/1.0.2.1.json` (or the latest `<build>.json` in `letilav0/VISE/profiles/`)
  - Host C ABI & built-in host natives: `https://raw.githubusercontent.com/letilav0/VISE/main/sdk/include/vise.h` and `https://raw.githubusercontent.com/letilav0/VISE/main/sdk/include/vise_builtins.hpp`
- **Prefer verified natives over raw RVAs:** When adding a feature or fixing a bug, check whether a documented native (via `invoke_native` / `vise_natives.hpp`) or VISE host API already exposes the needed state or action before introducing new hardcoded binary RVAs or inline hooks.

## Mandatory Preflight
Before committing or opening a PR, run the single-command preflight:

```powershell
powershell -ExecutionPolicy Bypass -File scripts/check.ps1
```

To auto-format all C++ sources with `.clang-format` before checking:

```powershell
powershell -ExecutionPolicy Bypass -File scripts/check.ps1 -Fix
```

## Code Quality & Linting Rules
- Compiler warnings are errors (`/W4 /WX` on MSVC; `-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wnull-dereference -Wformat=2 -Werror` on GCC/Clang).
- Formatting is enforced by `.clang-format` (`clang-format --dry-run --Werror`) across `src/` and `tests/`.
- Static analysis is enforced by `.clang-tidy` (`WarningsAsErrors: '*'`) on `src/core/`.
- **No bare suppressions**: Never write bare `// NOLINT`, `// NOLINTNEXTLINE`, or `// NOLINTBEGIN`. Any suppression must name the specific check AND include a justification after `--`, e.g. `// NOLINT(check-name) -- concrete reason`.
- Linux CI runs `mt_tests` under AddressSanitizer + UndefinedBehaviorSanitizer (`-DMT_ENABLE_SANITIZERS=ON`) and enforces `gcovr` line coverage on `src/core/`.

## Hygiene & Git Rules
- Never include game titles, publisher/studio trademarks, port names/links, or local user paths (PII) in tracked files, commit messages, or PR descriptions.
- Never add AI co-author trailers (`Co-Authored-By`) to commits.
- Use Conventional Commit subjects (`feat:`, `fix:`, `chore:`, `refactor:`, `test:`, `docs:`).
- **Player-friendly release notes (`BEGIN_COMMIT_OVERRIDE`):** Write user-facing changelog entries (`feat:`, `fix:`, `perf:`) in plain, non-technical language describing what regular players actually see or feel (avoid internal function names, hook mechanics, ABI structs, or file paths). Never rely on hand-editing `CHANGELOG.md` on a `release-please` branch because subsequent merges into `main` regenerate and overwrite it. Instead, include a `BEGIN_COMMIT_OVERRIDE` / `END_COMMIT_OVERRIDE` block at the bottom of the PR description (works for both open and already squash-merged PRs, and supports multiple conventional commit lines per PR) so `release-please` keeps the player-friendly wording permanently across future merges.
- **New Feature Alert for major features:** Whenever a PR introduces a major, player-facing feature (not minor tweaks, internal refactors, or routine bug fixes), remember to add a one-time in-game feature alert (`src/core/feature_alert.hpp`) so existing players are notified of the new feature and know how to use or configure it.
