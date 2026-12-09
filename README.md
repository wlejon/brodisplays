# brodisplays

[![CI](https://github.com/wlejon/brodisplays/actions/workflows/ci.yml/badge.svg)](https://github.com/wlejon/brodisplays/actions/workflows/ci.yml)
[![CodeQL](https://github.com/wlejon/brodisplays/actions/workflows/codeql.yml/badge.svg)](https://github.com/wlejon/brodisplays/actions/workflows/codeql.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

Standalone C++20 cross-platform library for display enumeration, mode
configuration, EDID parsing, DPI/scale, HDR metadata, color profiles, night
light / gamma control, Linux panel backlight, and test-then-revert safety.

Part of the **[bro ecosystem](https://github.com/wlejon/bro/blob/main/docs/ecosystem.md)**.
[brocompositor](https://github.com/wlejon/brocompositor) uses its display
topology on Windows and macOS, and tests against it on Linux.

## Platforms & Capabilities

| Area | Windows | Linux | macOS |
| :--- | :--- | :--- | :--- |
| **Backends** | CCD (fallback: GDI) | Wayland `wlr-output-management` -> X11 XRandR (XCB) -> DRM sysfs | CoreGraphics + IOKit |
| **EDID & Scale** | CCD / WMI + Per-Monitor DPI v2 | XRandR / sysfs + Wayland/XRandR scale | IOKit EDID + Retina scale |
| **Night Light** | GDI gamma ramp | KWin / GNOME D-Bus -> `wlr-gamma-control` -> RandR gamma | CoreGraphics transfer table |
| **Confirm Store** | CCD database / GDI registry | Session only | WindowServer preferences |
| **Backlight** | Unavailable (`nullptr`) | `/sys/class/backlight` + logind `SetBrightness` + inotify | Unavailable (`nullptr`) |

Unsupported features return explicit errors rather than synthetic values.
Temporary mode changes roll back automatically on timeout or service
destruction unless confirmed.

## Quick Start

```cpp
#include <brodisplays/brodisplays.h>
#include <iostream>

int main() {
    std::string err;
    auto service = brodisplays::DisplayService::create({}, &err);
    if (!service) return 1;

    for (const auto& d : service->snapshot().displays) {
        std::cout << d.name << " (" << d.current_mode.width << "x"
                  << d.current_mode.height << " @ " << d.current_mode.refresh_rate
                  << " Hz, scale " << d.scale.factor << ")\n";
    }

    brodisplays::DisplayConfigChange change{.display_id = service->snapshot().displays[0].id,
                                            .width = 1920, .height = 1080, .refresh_rate = 60.0};
    if (service->apply_temporary_configuration(change, std::chrono::seconds(15)).ok) {
        service->confirm_configuration(); // or revert_configuration()
    }
}
```

## Building

Requires CMake 3.24+ and a C++20 compiler.

```bash
# Linux (Debian/Ubuntu; Arch: wayland libxcb libxau glib2)
sudo apt install cmake ninja-build pkg-config libwayland-dev libwayland-bin \
    libxcb1-dev libxcb-randr0-dev libxau-dev libglib2.0-dev
cmake -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-release --parallel 4
ctest --test-dir build-release --output-on-failure
```

```powershell
# Windows (MSVC 2022)
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

```bash
# macOS (Apple Clang 15+)
cmake -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-release --parallel 4
ctest --test-dir build-release --output-on-failure
```

### Consuming in CMake

```cmake
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/bro_deps.cmake)
bro_dependency(brodisplays)
target_link_libraries(my_app PRIVATE brodisplays::brodisplays)
```

Options: `BRODISPLAYS_BUILD_TESTS`, `BRODISPLAYS_COVERAGE`, `BRODISPLAYS_WITH_GIO` (Linux D-Bus/GSettings night light & logind brightness), and `BRODISPLAYS_ENABLE_API` (Bronze JS binding `brodisplays_api`, default `ON` when top-level — resolves `bronze` via `bro_dependency()`).

Plain `ctest` never alters live display settings; set
`BRODISPLAYS_TEST_MUTATE=1` to run mode-switch and gamma tests.

## Documentation

- [Architecture & Platform Backends](docs/architecture.md) — backend matrix,
  EDID parser, test-then-revert mechanics, night light, Linux backlight,
  directory structure, event loop examples, and full test matrix.

## License

[MIT](LICENSE)
