# NativeTransmission Agent Guidelines

## Architecture Invariants
- **Pure Core (`src/core/`)**: Pure C++20 logic only. No Windows headers (`<windows.h>`), no VISE SDK headers, no game memory reads, no WinHTTP/HID/SDL/GameInput calls. Everything in `src/core/` compiles and runs natively on both Windows (MSVC) and Linux (GCC/Clang) and is covered by `mt_tests` (doctest) and sanitizers.
- **Thin Plugin Shell (`src/plugin/`)**: Windows x64 VISE `.asi` plugin, inline/mid-function hooks, HUD rendering, pause menu UI, and input interception. Keep business logic in `src/core/` so it stays unit-testable and sanitizer-checked.
- **Hot-Path Discipline**: Never perform heap allocations, mutex locks, or disk/network I/O inside gameplay hooks (`gearbox_hook.cpp`, `mid_hooks.cpp`, input hooks) or per-frame simulation ticks. Use lock-free atomics and fixed-size value types (`src/core/shared_state.hpp`).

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
