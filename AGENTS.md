# brodisplays — Agent Guide

## Role & API Surface
- **Role**: Cross-platform C++20 display enumeration, mode configuration with test-then-revert rollback safety, EDID parsing, DPI/scale, HDR/ICC metadata, night light/gamma control, and Linux panel backlight management.
- **Namespace**: `brodisplays` (umbrella header `<brodisplays/brodisplays.h>`).
- **JS API status**: Ships optional `brodisplays_api` (`BRODISPLAYS_ENABLE_API`, `ON` top-level / `OFF` embedded) via `<brodisplays/api.h>` and `src/api/`.
- **Consumers**: `bro` (`brodisplays_api`) and `brocompositor` (display topology on Windows/macOS, Linux tests).

## Build & Test
```bash
# Linux / macOS (Ninja)
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure

# Windows (MSVC / Visual Studio 2022)
cmake -B build
cmake --build build --config Release --parallel 4
ctest --test-dir build -C Release --output-on-failure
```
- **Mutating tests require `BRODISPLAYS_TEST_MUTATE=1`**: plain `ctest` never alters live display modes or gamma ramps; mode-switch, confirm, and gamma tests exit `77` (skipped) unless `BRODISPLAYS_TEST_MUTATE=1` is set.
- Linux CI runs against an Xorg dummy display (`.github/ci/start-xorg-dummy.sh`), headless `sway`, and private session servers (`kwin`, `mutter`, `Xvfb`).

## CMake Targets & Options
- **Targets**: `brodisplays` (alias `brodisplays::brodisplays`, static library) and optional `brodisplays_api`.
- **Options**:
  - `BRODISPLAYS_BUILD_TESTS` (`ON` top-level / `OFF` embedded) — build ctest suite.
  - `BRODISPLAYS_ENABLE_API` (`ON` top-level / `OFF` embedded) — build Bronze JS API (`brodisplays_api`).
  - `BRODISPLAYS_WITH_GIO` (Linux, default `ON` when `gio-2.0` is found) — KDE/GNOME night light and logind `SetBrightness`.
  - `BRODISPLAYS_COVERAGE` (`OFF`) — atomic gcov instrumentation (GCC/Clang, top-level only).

## Dependencies
- Core `brodisplays`: zero sibling dependencies.
  - Linux: `wayland-client`, `wayland-scanner` (`libwayland-bin`), `xcb`, `xcb-randr`, `xau`, `Threads`, optional `gio-2.0`.
  - Windows: Win32 CCD/GDI/WMI/DXVA2/Shcore system libraries.
  - macOS: CoreFoundation, CoreGraphics, ColorSync, IOKit, Cocoa, AppKit (`OBJCXX` with `-fobjc-arc`).
- Optional `brodisplays_api`: resolves `bronze` (`GITHUB wlejon/bronze`, pulling `brass`) via `cmake/bro_deps.cmake` (existing target → sibling `../<name>` → GitHub `main` head; no git submodules or commit pins).

## Directory Map
- `include/brodisplays/` — public headers (`brodisplays.h`, `api.h`, `display_service.h`, `backlight.h`, `edid.h`, `event_queue.h`, `types.h`).
- `src/` — `common/`, `linux/` (Wayland, XCB X11, DRM sysfs, `backlight/`), `win/`, `mac/`, and `api/`.
- `protocols/` — `wlr-output-management-unstable-v1.xml`, `wlr-gamma-control-unstable-v1.xml`.
- `tests/` — `common/`, `linux/`, `win/`, `mac/`, and `test_displays_api.cpp`.
- `docs/architecture.md` — backend matrix, usage patterns, and test suite reference.

## Invariants
- Keep every source and documentation file strictly under 1,000 lines; decompose oversized files.
- Edit sibling dependencies in `../bronze` or `../brass`, never inside a build tree's `_deps/<name>-src`.
- Never return synthetic/mock values from public APIs; unsupported capabilities must return explicit errors (or `nullptr` for `BacklightManager` on Windows/macOS).
- Keep X11 on XCB (never Xlib) so unresponsive servers time out via the watchdog rather than killing the host process.
- On Windows MSVC, keep the DLL CRT (`/MD`/`/MDd`) for `brodisplays_api` compatibility with `bronze_runtime_shared.dll`.
