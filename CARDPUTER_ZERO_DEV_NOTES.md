# Cardputer Zero — Developer Notes

Research notes gathered 2026-11-19 from the M5Stack docs (docs.m5stack.com/en/CardputerZero), the
CardputerZero GitHub org (github.com/CardputerZero), and its official dev guide (cardputerzero.github.io).

## 1. What it is (vs. CardputerADV)

| | CardputerADV | Cardputer Zero |
|---|---|---|
| CPU | ESP32-S3 (bare-metal / Arduino) | Raspberry Pi CM0, RP3A0 (BCM2837), 4× Cortex-A53 @ 1 GHz, **aarch64** |
| RAM | ~512 KB + PSRAM | 512 MB |
| OS | none (firmware) | **Raspberry Pi OS (Debian 13 "trixie") arm64**, built via a pi-gen fork. Default user `pi` (set in the imager) |
| Display | 240×135 ST7789 | **320×170** ST7789V3, 1.9", exposed as a Linux framebuffer (`fb_st7789v`, often `/dev/fb1`) |
| Keyboard | GPIO matrix | 46-key, TCA8418 I2C controller (0x34), exposed as a **Linux evdev** input device |
| App model | flash one firmware (or a launcher SD loader) | many apps installed as **`.deb` packages**, started by the **APPLaunch** launcher |
| Language | C++/Arduino | anything that runs on Linux: C/C++ (LVGL, SDL2, Qt), Python, Rust… |

Other hardware: BMI270 IMU (0x68), BMM150 magnetometer (standard SKU only), ES8389 audio codec + 1 W speaker,
MEMS mic, 3.5 mm TRRS, IR TX (G12)/RX (G13), RX8130CE RTC, BQ27220 fuel gauge, 1750 mAh battery, 2.4 GHz Wi-Fi
plus BT, USB-A + 2× USB-C (USB hub and 10/100 Ethernet in host mode), IMX219 camera (standard SKU), microSD
boot (32 GB included on the standard SKU), Grove (UART by default, switchable to I2C1), 14-pin EXT header
(SPI0, I2C1, UART, GPIO). The Lite SKU has no camera, IMU, magnetometer or SD card.

## 2. Getting onto the device

- **Flash:** use M5 Imager (github.com/CardputerZero/m5stack-imager/releases). Set the username, password,
  Wi-Fi and SSH there, or in the first-boot wizard.
- **SSH:** enable SSH, then find the IP in the **IP Panel** app or in Settings.
- **ADB:** set the USB-SW slider to the left (Slave), turn on Settings → Developer → ADB, then connect the
  right-hand USB-C (USB-C2). `adb shell` and `adb push local remote` work.
- **Exit an app:** long-press ESC to return to HOME. fn+J takes a screenshot. fn+H shows app help.
- **Logs:** `sudo journalctl -u APPLaunch.service -f`
- **Restart the launcher:** `sudo systemctl restart APPLaunch.service`

## 3. How apps work: the APPLaunch contract

APPLaunch is the home-screen carousel. It runs as root under systemd. It finds apps by scanning
`/usr/share/APPLaunch/applications/*.desktop`. It polls inotify every 3 s, but restarting the service is
the reliable way to pick up a new app.

```ini
[Desktop Entry]
Name=Lapsed
Exec=bin/run-lapsed          # or an absolute path such as /usr/bin/lapsed
Terminal=false               # true = run inside APPLaunch's PTY console (CLI apps only)
Icon=share/images/lapsed.png # relative paths resolve under /usr/share/APPLaunch
Type=Application
```

Parser rules:
- The header must be exactly `[Desktop Entry]`. `Name` and `Exec` are required.
- `Terminal=false` runs the program with `execlp(path)`: no arguments and no shell. Put any arguments,
  environment variables or `cd` in a wrapper script under `bin/`.
- `Terminal=true` splits the command on whitespace, with no shell quoting.
- If two entries have the same `Exec`, the second one is skipped.
- `Sysplause=true` waits for a key press after a terminal app exits.

Lifecycle:
- APPLaunch pauses its own UI while a GUI child app runs, then redraws the home screen when the app exits.
- On a long HOME/ESC hold, APPLaunch sends `SIGINT`, then `SIGKILL` if the app is still running. Handle
  `SIGINT` and exit cleanly so the framebuffer and input recover properly.
- UX convention: a short ESC press goes back one level or closes a modal. A long ESC press exits the app.

Device paths:
- Desktop entries: `/usr/share/APPLaunch/applications/`
- Binaries and wrappers: `/usr/share/APPLaunch/bin/`
- Icons: `/usr/share/APPLaunch/share/images/` (square PNG, 256×256 recommended)
- Fonts: `/usr/share/APPLaunch/share/font/`
- Per-user config: `$HOME/.config/<YourApp>/`
- Default system fonts: DejaVu Sans/Serif, JetBrains Mono, Noto CJK. Use 12 px or larger.

## 4. Display and input specifics

- **Framebuffer:** RGB565, 320×170. **Do not hard-code `/dev/fb0`.** Use `LV_LINUX_FBDEV_DEVICE` or
  `APPLAUNCH_LINUX_FBDEV_DEVICE` when set. Otherwise scan `/proc/fb` for `fb_st7789v`:
  `awk '/fb_st7789v/ {print "/dev/fb" $1}' /proc/fb`
- **Keyboard evdev:** `/dev/input/by-path/platform-3f804000.i2c-event`. The launcher also honors
  `APPLAUNCH_LINUX_KEYBOARD_DEVICE`. The keymap is `/usr/share/keymaps/tca8418_keypad_m5stack_keymap.map`.
  Modifiers (sym, shift, fn) are handled by the system, so apps receive normal key codes: F1–F12, arrows,
  Home/End, PgUp/PgDn and so on.
- **Recommended key design (official guide):**
  - The number keys **4–8** sit directly under the screen. Use them as soft keys and draw 22×22 icons
    centered at x = 49, 105, 161, 217, 273 and y = 153.
  - When you are not in a text-input mode, treat **F/Z/X/C as Up/Left/Down/Right** without needing fn.
  - Enter, Space and ESC are the other primary keys.
  - The standard top bar is 20 px tall.
- **Typography for 320×170:** Montserrat 10 for body text, 12 for emphasized values, 14 for titles.
  Avoid 16 or larger except for splash screens.

## 5. App frameworks (in order of preference)

1. **LVGL 9.5 + CMake: the official Template.** Repo: github.com/CardputerZero/Template.
   - Builds a desktop SDL simulator on macOS or Linux, drawn at native 320×170 inside a device-shell window.
     This is the fast UI loop.
   - Builds a device target with Linux fbdev + evdev, or optionally DRM.
   - Structure is MVVM-ish: `BaseScreen`, `BaseWidgets`, `BaseModel`, `BaseViewModel`, and reactive LVGL
     observer bindings.
   - Dependencies: LVGL (FetchContent), fmt, libpng, libjpeg-turbo, SDL2, FreeType. CMake 3.31 or newer.
   - Mac simulator setup:
     `brew install cmake ninja libpng jpeg fmt sdl2 freetype dpkg zlib`
     `cmake --preset darwin-arm64 && cmake --build --preset darwin-arm64-dbg`
   - Cross-build: `cmake --preset cp0-cross && cmake --build --preset cp0-cross-rel`. It needs
     `aarch64-linux-gnu-gcc`, and the toolchain file auto-downloads the BSP sysroot (`sdk_bsp.tar.gz`
     v0.0.4 from M5CardputerZero-UserDemo releases).
   - Package: `cmake --workflow --preset cp0-cross-package` writes `dist/<App>_<ver>_rev1_arm64.deb`.
     **CPack is meant to run on a Debian host**, so on a Mac use Docker or the CI build.
   - Deploy: `REMOTE_USER=pi REMOTE_HOST=<ip> ./deploy.sh`, then on the device run
     `sudo apt install ./<pkg>.deb`.
   - Scaffold: `czdev new <name>` (from AppBuilder). It renames the placeholders and icons so packages
     don't collide.
2. **SCons + M5Stack_Linux_Libs SDK.** This is what the launcher and built-in apps (Calculator, Store) use.
   It has profiles such as `linux_x86_sdl2_config_defaults.mk` and `mac_cross_cp0_config_defaults.mk`,
   and the `cp0_lvgl` platform layer, which gives C APIs for Wi-Fi, battery, backlight, the filesystem and
   so on, plus `AppPage` bases. It is heavier, about 800 MB of SDK.
3. **Other runtimes** (examples are in github.com/CardputerZero/AppBuilder/examples):
   - SDL2, Qt and PyQt5
   - Tkinter
   - Rust on the framebuffer
   - **Python with PIL + numpy + python-evdev writing RGB565 directly to the framebuffer.** No
     cross-compiling is needed; package a wrapper plus a `.py` file as an `Architecture: all` deb.
   - Many sample games and demos: Tetris, 2048, Clock, WifiScan, SysDashboard, NES emulator and others.

## 6. Packaging and publishing

`.deb` layout (Template style):
- `/usr/bin/<app>`
- `/usr/share/<app>/` for assets
- `/usr/share/APPLaunch/applications/<app>.desktop`
- `/usr/share/APPLaunch/share/images/<app>.png`
- optionally `/etc/<app>.conf`
- Control file: `Architecture: arm64`, `Section: APPLaunch`, and a lowercase package name with no
  underscores for the store.

App Store (optional) via `app-builder.json` with a `store` section:
- summary of 80 characters or fewer
- 1–2 categories
- 1–6 screenshots, each exactly 320×170 PNG
- square icon, 128–512 px
- SPDX license
- author `display_name`
- 4-character unique `share_code`
- all 7 permission booleans
- Template placeholders ("TODO", "Your Name", etc.) are auto-rejected.
- Apps that run as root can't be published.
- Publish with `czdev login`, then `czdev publish --deb …`, which opens a PR against
  CardputerZero/packages. The web portal is dev.cardputer.cc.
- The first release needs a demo video from a real device in the PR. Later updates auto-merge.
- AppBuilder also has a GitHub Actions "Build DEB Package" workflow that cross-compiles any public repo
  that has an `app-builder.json`.

## 7. Key references

- Template: https://github.com/CardputerZero/Template
- AppBuilder / czdev / examples: https://github.com/CardputerZero/AppBuilder
- Official agent skill (contract plus packaging helper): https://github.com/CardputerZero/skill
- Launcher source plus docs (input system, cp0_lvgl API, packaging): https://github.com/CardputerZero/launcher
- Dev guide and key spec: https://github.com/CardputerZero/cardputerzero.github.io/tree/main/docs/en
- Built-in app sources (good real-world examples): Calculator, Compass, Piano, Files, Music, IR-Remote, etc.
  in the CardputerZero org
- Schematic: https://m5stack-doc.oss-cn-shenzhen.aliyuncs.com/1243/C154-CardputerZERO_SCH_V0.6.1_20260702.pdf

## 8. Open questions to confirm on the real device

- Which `/dev/fbN` the ST7789V actually is (`cat /proc/fb`).
- Whether Homebrew's `aarch64-unknown-linux-gnu` formula provides binaries named `aarch64-linux-gnu-gcc`,
  which is the name the Template toolchain looks for. If not, symlink them or build in Docker.
- Which OS image and APPLaunch versions are installed: `cat /etc/os-release`, `dpkg -l | grep -i applaunch`.
