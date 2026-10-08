# G920 hardware acceptance checklist

Mount the wheel securely and keep hands clear during any force test.

1. Open Cross920 and confirm the menu shows **Logitech G920**, the HID++ slot count, gain, and steering rotation. Connection must not move the wheel beyond its normal device startup calibration.
2. Turn the wheel, press each pedal, D-pad direction, paddle, button, and optional shifter position. Confirm the live input values change and return to neutral correctly.
3. Choose **Safe Force Test**, read the warning, and confirm only after the wheel is secure. Verify a light force in both directions for two seconds and no remaining force afterward.
4. Install or repair Assetto Corsa. Run `cross920-diag.exe` in the game directory and confirm exactly one Logitech G920, four axes, one POV, 32 buttons, and force feedback.
5. In Assetto Corsa, bind steering, accelerator, brake, clutch, paddles/buttons, and the optional shifter. Verify constant force direction, spring, and damper.
6. Drive for ten minutes. Confirm there is no input lag, duplicate-effect oscillation, or growing command delay.
7. Repeat while pausing, switching focus, exiting the game, quitting Cross920, and unplugging USB. No test may leave a stuck force.
8. Run Repair twice, confirm it remains installed, then Uninstall and confirm the original DLL and bottle configuration were restored.

If any step fails, choose **Stop All Forces**, then **Export Diagnostics** before reconnecting the wheel.
