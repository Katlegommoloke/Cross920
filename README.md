# Cross920

Cross920 is a GPL-3.0 bridge for using a Logitech G920 with 64-bit Windows games in CrossOver on Apple Silicon. The supported configuration is CrossOver 26.3, a bottle named `Windows 11`, Assetto Corsa (`acs.exe`), and Assetto Corsa Competizione (`AC2-Win64-Shipping.exe`).

It contains:

- `Cross920.app`, a native menu-bar service with live inputs, safe motor controls, diagnostics, and a reversible installer.
- `dinput8.dll`, a 64-bit DirectInput 8 proxy that preserves Wine input when available and injects one stable virtual G920 when it is not.
- `cross920-diag.exe`, a Windows-side enumeration utility.

No kernel extension or paid Apple developer account is required. Runtime components are self-contained; Homebrew is only used to install build tools.

## Safety

Connecting a wheel only performs HID++ discovery, reads its capabilities, resets effects, and sets the default gain to 50%. Cross920 never starts a motor test automatically. The menu-bar **Safe Force Test** requires confirmation that the wheel is secured, applies an approximately 1.5% sine force for two seconds, and always stops, destroys, and resets the effect.

The Windows client sends a heartbeat every 100 ms. If a game crashes, disconnects, or stops responding for 500 ms, the Mac service clears all forces. Gameplay effects also carry a 400 ms hardware expiry that the heartbeat renews, so an abrupt service failure cannot leave an infinite force active. Quitting the app and unplugging the wheel also trigger cleanup.

## Build

Requirements:

- Apple Silicon Mac with Xcode Command Line Tools
- CMake and MinGW-w64 (`brew install cmake mingw-w64`)

Build the complete matched package:

```sh
./scripts/build-all.sh
```

The script creates one private build token shared by the app and DLL, builds both architectures, runs the native protocol tests, embeds the Windows files into the app, and applies a local ad-hoc signature.

Outputs: `build-macos/Cross920.app` and the ready-to-share `dist/Cross920-0.5.7.zip`.

## Dashboard

Cross920 opens a native dashboard with live steering-angle and pedal meters, a 32-button activity grid, readable D-pad direction, wheel/game/ACC status, gain and rotation controls, and one-click repair and diagnostic actions. The menu-bar service remains available when the dashboard window is closed.

## Install for Assetto Corsa

1. Connect and power the G920, then open `Cross920.app`.
2. Open the menu-bar item and choose **Install / Repair Assetto Corsa**, or choose Assetto Corsa under **Games** and approve **Install and Launch**.
3. Start Assetto Corsa from Cross920 or from the `Windows 11` bottle.

The installer auto-detects CrossOver, the bottle, and `acs.exe`; copies `dinput8.dll` beside `acs.exe`; sets `SDL_JOYSTICK_WHEEL_DEVICES=0x046d/0xc262`; enables WineBus SDL input; creates an `acs.exe`-scoped `dinput8=native,builtin` override; and tells the legacy `AssettoCorsa.exe` launcher to use the bottle's native .NET runtime. Existing files are backed up before replacement. **Uninstall from Assetto Corsa** restores those backups and removes the scoped overrides.

Use **Export Diagnostics** in the menu when reporting an issue. The proxy writes `cross920_proxy.log` beside `acs.exe` when that file already exists.

## Games menu and CrossOver controller test

Cross920 scans the `Windows 11` bottle's Steam library at:

`drive_c/Program Files (x86)/Steam/steamapps/common`

The **Games** submenu launches installed titles through Steam when a matching Steam manifest is available, or through the detected game executable otherwise. Choose **Refresh Game List** after installing or removing a title. Assetto Corsa and Assetto Corsa Competizione are supported Cross920 targets. For ACC, the installer places the proxy beside `AC2-Win64-Shipping.exe`, which is the executable that imports DirectInput; placing it beside the outer `acc.exe` launcher is insufficient.

For other games, Cross920 scans their 64-bit executables and offers the Cross920 setup only when it finds the process that imports DirectInput 8. Each game receives its own reversible proxy, backup, diagnostic utility, and executable-scoped Wine override. Games that use only XInput, Raw Input, or another controller API are left unchanged. Steam registration is not required for controller support.

The configured launchers are `ACC Launcher.exe`, `AMS2.exe`, `AssettoCorsa.exe`, and `pCARS2AVX.exe`. ACC supports both nested and standard directory layouts. AMS2 and Project CARS 2 receive overrides for both their standard and AVX executables. Keep Cross920 running before launching a game; the DLL alone cannot read the Mac's wheel. Close a game before repairing it.

The virtual wheel reports an attached force-feedback device and Logitech VID/PID, and honors per-axis signed ranges requested by games. Assetto Corsa requires the separate 64-bit simulator `acs.exe`; the launcher alone is not sufficient. If it is missing, use Steam's Verify integrity action to restore the game files.

The native reader detects the G920's Y/Z/Rz pedal layout and translates it to the public Z/Rz/Slider 0 DirectInput mapping. It also accepts the alternate Z/Rz/Slider HID layout. Version 0.5.4 fixes the previously ignored accelerator and shifted pedals. Per-effect runtime logging is limited to once per second to avoid hot-path external-disk I/O.

Version 0.5.5 polls input on a background worker, so game input reads copy the latest snapshot without waiting for network/USB replies. Snapshots older than 50 ms are rejected as input loss. TCP packet buffering is disabled on both ends; the 100 ms heartbeat and 500 ms force lease remain in place.

Version 0.5.6 also moves ordinary force updates and heartbeats off game threads. A single latest-value mailbox coalesces forces at up to 100 Hz without queue growth. Stop-all bypasses the limiter and clears queued forces under the same transmission lock.

Version 0.5.7 resolves DirectInput wildcard data-format requests to distinct physical objects. This restores buttons, paddles, and D-pad input in standard `c_dfDIJoystick`/`c_dfDIJoystick2` formats and custom formats. Missing optional objects remain neutral; invalid required objects, bounds, and overlaps are rejected. The performance worker and axis mapping are unchanged.

`cross920-diag.exe --watch 30` records live and buffered button presses for a read-only Windows check. `cross920_format_tests.exe` exercises standard/custom wildcard formats without hardware or force effects; build it with the Windows targets and run it through CrossOver.

ACC repair backs up `Config/controls.json` and corrects only the Cross920 virtual wheel's steering and pedal axes to X/Z/Rz/Slider 0, leaving button assignments and other devices untouched. Uninstall restores that backup. For AMS2 and Project CARS 2, use a G920 or Custom Wheel preset with separate pedals, bind the four axes and paddles, and calibrate them; a G PRO preset can contain incompatible assignments.

Only one game or Windows diagnostic can hold the wheel lease at a time. Close the other games before testing, even if their windows are hidden.

For support and scripts, `Cross920.app/Contents/MacOS/Cross920 --list-games` lists the exact launcher and input targets. `--repair-game "Automobilista 2"` repairs one profile without opening the wheel or starting motor effects; `--launch-game "Automobilista 2"` uses its configured launcher.

Choose **Test Wheel Inside CrossOver** while no game is running to start the bundled Windows diagnostic. A successful result confirms that the bottle sees one DirectInput G920 with four axes, 32 buttons, one POV, force-feedback capabilities, and a live input snapshot.

The menu refreshes in real time while it is open. The first input line shows steering and all three pedals; the second shows the 32-bit button mask and POV value so every wheel control can be checked before launching a game.

CrossOver's **Installed Software** section lists registered Windows applications and dependencies, not connected USB hardware. The G920 is therefore not expected to appear in that list.

The synthetic fallback is loaded only by supported games through their scoped `dinput8.dll` override. It is therefore also normal for CrossOver's global **Game Controllers** control panel to remain empty when macOS/Wine SDL does not expose the physical wheel. Use Cross920's Windows diagnostic to verify the same controller path that Assetto Corsa uses.

## DirectInput mapping

| G920 control | DirectInput object |
|---|---|
| Steering | X axis |
| Accelerator | Z axis |
| Brake | Rz axis |
| Clutch | Slider 0 |
| D-pad | POV 0 |
| Wheel and shifter controls | Buttons 1–32 |

Supported force types are constant, ramp, sine, square, triangle, sawtooth up/down, spring, damper, friction, inertia, autocenter, envelopes, duration, delay, direction, and gain. G920 condition effects use hardware slots; time-varying variants are combined and sampled at a capped 100 Hz.

## Validation

Automated tests cover HID++ framing and reply matching, signed force conversion, constant/condition/periodic encoders, gain clamping, malformed requests, and protocol layout. Hardware and Assetto Corsa acceptance tests require a connected, securely mounted G920; see [`docs/HARDWARE_TEST.md`](docs/HARDWARE_TEST.md).

## License and attribution

Cross920 is licensed under GPL-3.0. The DirectInput proxy began from Wheelio's GPL-3.0 proxy architecture. Protocol implementation was independently written from the Linux kernel's `hid-logitech-hidpp` documentation and source. See [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md).
