# CrossOver controller repair — 8 October 2026

## Changes

- Game discovery no longer requires a Steam app manifest for DirectInput support.
- Launch profiles use the user's ACC Launcher.exe, AMS2.exe, AssettoCorsa.exe, and pCARS2AVX.exe.
- Both standard and AVX AMS2/Project CARS 2 processes get scoped overrides.
- The virtual G920 reports attached status and VID/PID, supplies real object identities, and honors requested signed axis ranges in immediate and buffered input.
- ACC repair preserves its original controls.json and changes only the virtual G920's four axis bindings. Throttle is Z, not Y; normalized pedal input increases when pressed.
- Windows diagnostics now exercise ANSI and Unicode, attached/FFB capabilities, VID/PID, object identity, signed-range round trips, and live input. Failure exits nonzero. No motor test is started.
- Version 0.5.4 fixes the actual G920 HID pedal descriptor: Y accelerator, Z brake, Rz clutch. The old reader ignored Y and assumed Z/Rz/Slider. A descriptor-aware fallback retains the alternate layout.
- Per-effect log output is rate limited to once per second instead of writing two or three disk records for every force update.
- Version 0.5.5 moves input polling to a background worker. Game calls copy a synchronized snapshot; snapshots older than 50 ms are rejected. Both TCP endpoints disable small-packet buffering. Force heartbeat and lease limits are unchanged.
- Version 0.5.6 also moves ordinary force and heartbeat transmission off game threads. A bounded latest-value mailbox limits force updates to 100 Hz. Stop-all immediately clears queued updates and uses the same send lock to prevent delayed force reactivation.
- Version 0.5.7 fixes DirectInput wildcard format resolution. Standard joystick formats request buttons with DIDFT_ANYINSTANCE; treating that wildcard as button 65535 caused all buttons/paddles to be dropped. Requests now bind to distinct canonical buttons/axes/POV objects, with neutral unsupported optional objects and validation of required objects/offsets.

## Verified

- Protocol, game-profile/backup/idempotence, and loopback server integration tests passed.
- AMS2-directory Windows diagnostic: one G920 in both ANSI and Unicode; four axes, 32 buttons, one POV; signed live input and buffered input passed.
- Actual AMS2 launch spawned AMS2AVX.exe, loaded the bridge, enumerated the G920, and read buffered and immediate input. The user confirmed steering works but pedals/buttons do not. The selected in-game profile was Logitech G PRO Separate Pedals; its assignments need correction and calibration.
- Actual ACC launch through ACC Launcher.exe detected one G920 and initialized constant force and damper. Before the repair, the user reported no visible input response. Corrected axes and range handling require a post-repair in-game check.
- BeamNG's existing DLL hash and bindings were left unchanged.
- The first Project CARS 2-directory diagnostic enumerated both interfaces but could not read live input while another game held the lease. A subsequent attempt also failed because the Mac service was not running. These are not recorded as successful input tests.
- With the updated service running and other games closed, the Project CARS 2-directory diagnostic passed: exactly one ANSI/Unicode G920, all object identities/properties, signed input, and buffered events; zero failures and no motor effect started.
- A post-range-repair ACC session accepted input, but the user observed shifted pedals. Raw HID inspection and two read-only traces identified the ignored accelerator axis and confirmed corrected accelerator, brake, clutch, and paddle readings.
- The Windows Logitech Gaming Registry Service was measured at approximately 100% of one core and stopped via sc.exe. Its startup configuration was not changed; it may return on a bottle restart. No Logitech files were removed.
- The user confirmed all ACC controls correct after the physical pedal fix, but severe slowdown remained. Windows input reads measured 1.220 ms each before the worker change and below 0.001 ms after it (100 calls). This is game-thread call time, not end-to-end physical input latency. Gameplay performance remains subject to the next acceptance test.
- On 0.5.5, the user completed a smooth first ACC lap but reported the CPU warning and slowdown returning on the second lap. Performance is not considered fixed. Inspection found force sends still using the network lock on game threads with no update rate limit; 0.5.6 addresses that remaining bridge path.
- Build 0.5.6 passed protocol/cache/mailbox, game-profile, and loopback integration tests with networking enabled. The installed Windows diagnostic passed with zero failures and measured 0.000169 ms per cached game-thread input read. Matching DLL SHA-256 `bf95f429fdefdc68c12bf952e0da49ce446c24beb0db58a7581679e127b74ff0` was verified in ACC, AMS2, and Project CARS 2. ACC was relaunched for a two-lap performance and physical force-feedback acceptance check; its log shows active signed force updates.
- The user subsequently completed three ACC laps without performance issues on 0.5.6. This confirms that session's performance acceptance, not yet a longer stability run or explicit physical force-direction acceptance.
- The user then reported buttons, LSB/RSB, and paddles not bindable in the three games. A new read-only raw HID trace showed button/paddle transitions reaching macOS; the wildcard format bug explains their loss in the Windows bridge. Windows regression tests passed for both standard joystick formats, custom explicit/wildcard buttons, optional objects, bounds, and malformed formats. Live Windows button and in-game checks follow installation.
- After installing 0.5.7, Windows live and buffered traces captured both paddles (buttons 5/6), all four face buttons (1–4), and additional wheel buttons (7, 9, 10), with press/release transitions and zero failures. The user reported pressing all six LSB/RSB/A/B/X/Y controls during the longer trace; exact physical LSB/RSB identification and game binding acceptance still require the in-game check. All three game DLL hashes match the built 0.5.7 artifact. Native tests and the Windows wildcard-format tests passed.

## Remaining gates

- Verify restored buttons/paddles in Windows and in-game, and confirm physical force direction during a secured-wheel driving test. Correct ACC steering/pedal assignments and three smooth laps have been confirmed by the user; earlier reports of all controls correct did not establish button-binding acceptance.
- Finish AMS2 and Project CARS 2 in-game calibration and gameplay acceptance. Close other games before testing: only one client gets the wheel lease.
- Assetto Corsa's acs.exe is absent. Its Steam content log reports missing staged update files; the T5 has approximately 3 GB free. Restore the simulator using Steam after resolving storage. No game data was deleted.

Artifacts: dist/Cross920-0.5.7.zip and dist/Cross920.app. Runtime installed at /Users/katlego/Applications/Cross920.app to avoid file-provider signing metadata changes in the synced source workspace. Previous performance-working app retained at /tmp/Cross920-0.5.6-before-buttons.app; previous version ZIPs are preserved.
