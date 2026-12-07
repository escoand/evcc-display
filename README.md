# evcc Display (native LVGL)

A native touchscreen dashboard for a Raspberry Pi with the **original official
7-inch DSI Touch Display, 800 x 480 landscape**. SDL is used for desktop development;
DRM/KMS and evdev run the same UI without a desktop on Raspberry Pi OS Lite.

Features: charging power, vehicle and home-battery SoC, session energy/duration/
average solar share, site power sources, idle surplus, waiting status, and
Smart / Slow / Fast touch controls. Network requests run on a worker thread.
Failed requests and stale data are shown explicitly; controls require fresh
data, and mode selection reflects read-back rather than an optimistic result.

## Build and preview

The [development image](.devcontainer/Dockerfile) includes all native build and
headless test dependencies. On Windows, using `wslc` from PowerShell:

```powershell
git submodule update --init --recursive
wslc build -f .devcontainer\Dockerfile -t evcc-display-dev .
wslc run --rm --volume "${PWD}:/workspace" evcc-display-dev make -C /workspace -j2 test
```

Alternatively reopen the folder with VS Code Dev Containers. For wslc, set
`dev.containers.dockerPath` to `C:\Program Files\WSL\wslc.exe` on the host.
GUI forwarding is not configured automatically; Xvfb tests and screenshots
work without it. Build outputs are stored in the workspace's `build` directory.
For an interactive SDL preview, run on a Linux desktop/WSLg or configure display
forwarding.

Devcontainer or native Linux commands:

```sh
make -j2
make test
make BACKEND=DRM -j2 test

# Interactive, when a display server is available:
make preview

# Headless screenshot:
xvfb-run -a build/sdl/evcc-display --demo --run-for 3 \
  --screenshot build/sdl/demo.bmp
```

The [Makefile](Makefile) directly compiles C/C++ and builds static libraries;
it does not invoke CMake, Ninja, or another build generator. It builds directly
from the `libs/lvgl` and `libs/json` submodules, without downloading or extracting
dependencies. Initialize them with `git submodule update --init --recursive`
before building, or clone with `git clone --recurse-submodules`.
The supported revisions are LVGL **v9.6.0** and nlohmann/json **v3.12.0**.
The dashboard is created with LVGL's native C API and has no XML UI dependency.
Builds work offline once initialized.

System dependencies: GNU Make, Bash, C/C++17 compiler, binutils, pkg-config,
Git (for submodule setup), libcurl, FreeType, and SDL2 (development) or libdrm (production).
Python3 and Xvfb/xdotool are used by the tests, not the application build.
Objects and copied fonts are isolated by backend in `build/sdl` and `build/drm`.
If overriding `BUILD_ROOT` or `BACKEND`, use the same options on subsequent
commands.

Useful targets:

```sh
make -j2                         # SDL application, default
make preview                     # interactive SDL demo (requires a display)
make BACKEND=DRM -j2              # Pi DRM/evdev application
make test                        # all tests for the selected backend
make test-model test-dashboard    # focused C++ tests
make test-api                    # loopback HTTP contract tests
make test-ui                     # SDL/Xvfb render and pointer tests
make clean                       # remove selected backend outputs; retain library checkouts
make install DESTDIR=/tmp/stage PREFIX=/usr/local
```

Compiler/header dependencies (including library headers), LVGL source list
changes and compiler/linker flag changes trigger incremental rebuilds.
`CC`, `CXX`, `AR`, `CPPFLAGS`, `CFLAGS`,
`CXXFLAGS`, `LDFLAGS` and `LDLIBS` can be overridden normally.

## Runtime fonts

Make copies the four TTFs into the selected build directory's `fonts/` folder;
font changes require no C/C++ recompilation. `make install` installs them under
`PREFIX/share/evcc-display/fonts` alongside the executable and license notices.
Deploy that directory with the binary, not the binary alone.

On Linux, fonts are found relative to `/proc/self/exe`: first in `fonts/` beside
the executable, otherwise in `../share/evcc-display/fonts`. This works from an
unrelated working directory and with a relocated installation prefix.
`EVCC_FONT_DIR=/absolute/path/to/fonts` overrides discovery completely. Missing
or corrupt fonts are fatal startup errors, not silent built-in font fallbacks.

## Demo and live evcc

No URL means demo mode. `--demo` explicitly prevents real charger commands,
even when `EVCC_URL` is set. Demo states: `charging`, `idle`, `waiting`, `offline`.

```sh
build/sdl/evcc-display --demo --demo-state waiting
build/sdl/evcc-display --demo --language de
build/sdl/evcc-display --url http://evcc.local:7070 --loadpoint 1
# Or set EVCC_URL and, if required, EVCC_API_KEY in the process environment.
```

The UI language defaults to English; use `--language en|de` or set
`EVCC_LANGUAGE`. The command-line option takes precedence.

Use an origin URL without `/api`, query parameters, user information or a
reverse-proxy path prefix. `--loadpoint` is 1-based. Tokens are sent as Bearer
authentication, never printed. HTTPS verifies certificates; private CAs should
be installed in the operating system trust store. Plain HTTP does not protect
tokens in transit. Do not store credentials in this repository or command lines.

Polling is every 3 seconds after request completion. Data becomes stale at
10 seconds since the last successful response. Network errors disable controls
immediately, retain last-known readings when available, and recover on a
successful poll. A mode change is serialized; duplicate taps are rejected while
pending. Failure of either step is reported without automatic mutation retries.
Fresh state is read back even after a partial failure.

| Button | Current evcc API (0.316+) |
| --- | --- |
| Smart | `alwayscharge/off`, then `mode/smart` |
| Slow | `alwayscharge/on`, then `mode/smart` |
| Fast | `mode/now` |

Paths are POST `/api/loadpoints/N/...`. GET `/api/state` supplies confirmation.
Legacy `pv` and `minpv` states map to the corresponding legacy mode endpoints.
Legacy detection is field-based; tests cover representative fixtures, not every
evcc release. Unknown modes/types fail explicitly. `alwaysCharge=once` is not
confirmation of persistent Slow mode.

Source bar segments show **site supply**, not an inferred instantaneous solar
percentage for this charger. Session solar is a separate average. Powers are W
on the API and displayed as kW; `chargedEnergy` is converted from Wh to kWh as in
the upstream implementation. Missing optional readings are shown as `--`.
Battery discharge and grid import are positive. Idle surplus respects home
battery priority when that data is available.

Run `--help` for DRM device, touch-axis swap and bounded smoke-run options.

## Raspberry Pi installation

Build **on the Pi** for its architecture. The x86 container executable is not
an ARM deployment artifact; no cross-compilation toolchain is configured.

1. Use Raspberry Pi OS Lite 64-bit, connect the DSI panel and verify it works
   at 800 x 480. Modern Pi OS uses `vc4-kms-v3d` in
   `/boot/firmware/config.txt`; avoid legacy/FKMS drivers. Panel detection and
   overlays depend on Pi OS/model. Do not blindly overwrite boot configuration.
2. Install build dependencies:

   ```sh
   sudo apt update
   sudo apt install build-essential pkg-config git curl \
     ca-certificates libcurl4-openssl-dev libfreetype6-dev libdrm-dev
   make BACKEND=DRM -j2
   sudo make BACKEND=DRM install PREFIX=/usr/local
   ```

3. Identify the KMS card and the touchscreen. Card numbers are not stable
   between Pi models; use `/dev/dri/by-path/...` if available. Inspect
   `/sys/class/drm/card*-DSI-*/status` and use `modetest -M vc4 -c`
   (package `libdrm-tests`) for connector IDs. Use `/dev/input/by-path/...`
   or a device-specific udev symlink rather than assuming `event0`.
   `libinput list-devices`/`evtest` can help identify the correct input node.
4. Ensure no compositor or other display application owns DRM master.
   The service user needs video/render/input device access. Test manually
   before enabling autostart:

   ```sh
   /usr/local/bin/evcc-display --demo --drm-device /dev/dri/card1 \
     --touch-device /dev/input/by-path/REPLACE-WITH-TOUCHSCREEN
   ```

   Paths are examples, not defaults guaranteed for your Pi. `--connector ID`
   explicitly selects DSI when multiple outputs are attached. `--touch-swap`
   swaps axes; mirrored/rotated panels may require further calibration support.
   The current target is native landscape, not arbitrary panel rotation.

5. To install the example service after validating device access:

   ```sh
   sudo useradd --system --no-create-home --shell /usr/sbin/nologin \
     --groups video,render,input evcc-display
   sudo install -m 600 deploy/evcc-display.env.example /etc/evcc-display.env
   sudoedit /etc/evcc-display.env
   sudo install -m 644 deploy/evcc-display.service /etc/systemd/system/
   sudo systemctl daemon-reload
   sudo systemctl enable --now evcc-display.service
   journalctl -u evcc-display.service -f
   ```

   Adjust group names if the OS differs. The service reserves tty1 and
   conflicts with its getty; do not enable it on an occupied desktop/console.
   It does not configure a logind seat for you. Permission or DRM-master
   failures must be resolved for your OS rather than running the app as root.
   A network outage is displayed in-app; fatal device/startup failures cause
   a nonzero exit so systemd can restart it.

## Verification

Not verified: physical Pi panel, touch calibration, DRM ownership/seat setup,
systemd reboot/autostart, and a real evcc instance/charger.

`make test` runs model, dashboard and loopback API tests; the SDL build also
runs render and pointer tests under Xvfb. Tests never control a real charger.
A successful DRM build does not prove physical display or touch operation.

## Upstream and licenses

The design and surplus calculation are adapted from
[Tobias Marks' evcc-garage-display](https://github.com/tobymarks/evcc-garage-display).
[third_party/evcc-assets](third_party/evcc-assets) contains four TTF files,
icon definitions and license texts from upstream commit
[`71aad1a669a3fdc9e93dc9efd83b74e906524111`](https://github.com/tobymarks/evcc-garage-display/tree/71aad1a669a3fdc9e93dc9efd83b74e906524111).
The fonts and license texts are unchanged; the icon definitions have an updated
comment. These assets are repository files, not a submodule. Retain the notices
and rerun tests when updating them.

Upstream application code is MIT, Copyright (c) 2026 Tobias Marks and
contributors. Fonts are SIL OFL; Shopicons/Material Symbols are Apache-2.0.
`make install` installs the corresponding license texts.
