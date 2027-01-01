# rgbww_wall_panel

Sming-Graphics wall panel firmware for ESP32-S3 (GUITION 4848S040), built with
Sming.

## Current State

- The active panel UI uses Sming-Graphics. The previous LVGL screens remain in
  the repository for reference but are excluded from the firmware build.
- Favorites is the startup page and is always shown after a reboot.
- Lights is available from the header menu. Both pages currently show explicit
  deferred-content states until controller discovery is implemented.
- Tapping a menu item on release navigates only when the gesture starts and
  ends on the same item.
- Display dimming still uses the stored brightness and inactivity timeout. A
  touch that wakes a dimmed panel is consumed until release, so it cannot also
  select a menu item.
- Browser-based Wi-Fi setup remains available at `/` or `/setup` on the panel's
  local HTTP server.

## Build

From project root:

```bash
make SMING_ARCH=Esp32
```

If you need a clean rebuild:

```bash
make clean SMING_ARCH=Esp32
make SMING_ARCH=Esp32
```

## Runtime Architecture

Top-level composition starts in app/application.cpp:

- Creates the AppConfig database and AppWIFI provisioning stack.
- Loads persisted display brightness, timeout, and touch calibration.
- Initializes PSRAM, the RGB display, GT911 touch input, and backlight.
- Composes and renders the active Favorites/Lights scene with Sming-Graphics.
- Starts the HTTP server after networking initialization.

Detailed class relationships, event flows, and extension patterns are documented in framework.md.

## Where Things Live

- App bootstrap, rendering, and HTTP wiring: `app/application.cpp`
- Shell navigation model: `src/ui/WallPanelShell.h`
- Hardware lifecycle and idle/wake behavior:
  `app/HardwareInitService.h`, `app/HardwareInitService.cpp`
- Browser Wi-Fi setup: `app/WallPanelApiServer.cpp`,
  `app/WifiProvisioningPage.h`
- Parked LVGL implementation: `src/ui/` (not part of the active build)

## Shell Navigation

The 480x480 panel retains the fixed 64px header and left-side menu layout.
Favorites is the home page. Opening the header menu and tapping Lights switches
to its placeholder page; selecting Favorites returns. The shell deliberately
reports that controller and content data are deferred rather than presenting
an apparently working empty menu.

Scene composition is owned by `app/application.cpp`. Rendering continues until
Sming-Graphics completes every pass. If rendering or flush completion fails,
the shell reports the failure and retains no success-shaped fallback UI.

Focused host-side behavior tests can be run with:

```bash
tests/run-host-tests.sh
```

## Notes

- Repository includes external components under Components; do not update vendor docs when changing app logic.
- There may be unrelated dirty submodule pointers in local workspace state; keep commits focused on app files.
