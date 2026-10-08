# Third-party notices

## Wheelio

The Windows DirectInput proxy architecture is adapted from [Wheelio](https://github.com/ivonunes/wheelio), copyright its contributors, under the GNU General Public License version 3. Cross920 retains the same GPL-3.0 license. The macOS UI and older bridge structure also began from that project and were substantially rewritten for the G920 HID++ transport, authenticated protocol, input fallback, safety lease, installer, and diagnostics.

## Linux kernel HID Logitech HID++ driver

The G920 feature identifiers and packet semantics were implemented from the Linux kernel's [`drivers/hid/hid-logitech-hidpp.c`](https://github.com/torvalds/linux/blob/master/drivers/hid/hid-logitech-hidpp.c). Linux kernel source is GPL-2.0-only. Cross920 does not copy kernel source; it implements the documented device protocol independently.

## Wine and SDL

Cross920's installer configuration follows Wine's SDL input path and SDL's `SDL_JOYSTICK_WHEEL_DEVICES` hint. No Wine or SDL source is included in this repository.

No source from unlicensed community G920 forks is included.
