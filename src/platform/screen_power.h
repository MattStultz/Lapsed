#pragma once

namespace platform::screen_power {

// Turns the LCD backlight off/on. On the device this writes
// /sys/class/backlight/*/brightness (falling back to `sudo -n` when the file
// is root-only) and blanks the framebuffer; on the desktop simulator it is a
// no-op (the UI also draws a black overlay while the screen is "off").
void set_display_on(bool on);

// Restores the backlight if we turned it off. Call on every exit path.
void restore();

}  // namespace platform::screen_power
