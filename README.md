# Lapsed

Time lapse photography for the M5Stack **CardputerZero**. Pick an interval, press
**4**, and Lapsed takes a 1920×1080 photo on schedule. It keeps going in the
background with the screen off, and exports the result as an animated GIF or an
MP4.

Built on the official [CardputerZero Template](https://github.com/CardputerZero/Template)
(LVGL 9.5 + CMake). Device notes for this hardware are in
[CARDPUTER_ZERO_DEV_NOTES.md](CARDPUTER_ZERO_DEV_NOTES.md).

## Using it

| Screen | Keys |
| --- | --- |
| **Home** | Up/Down + Enter, or **4** New time lapse / **5** Open project |
| **New time lapse** | Up/Down change the value (hold to repeat), Left/Right switch between number and unit (seconds / minutes / hours / days), **4** Start |
| **Projects** | Up/Down + Enter or **4** open · **8** delete (asks for confirmation: **Enter** deletes, **ESC** cancels) |
| **Project** | **4** Start · **5** Export (when stopped) · **6** New time lapse (when stopped) · **7** View exports · **8** Stop |
| **Playback** | Enter/Space pause · Left/Right switch between exports · **ESC** back |
| **Export** | Up/Down frame rate (5–60 fps), **4** GIF · **8** MP4 |
| Anywhere | **ESC** back · hold **ESC** exit · **fn+H** help · **fn+J** screenshot |

F / X / Z / C work as Up / Down / Left / Right without holding fn, as the
CardputerZero key guide recommends.

Behaviour:

- **New projects** go in `~/Documents/lapsed/YYYYMMDDhhmm/`. If two start in the
  same minute, the second gets a `-2` suffix.
- **Countdown:** every start shows a 10-second countdown over the photo area
  ("Position the camera") before the first photo. The schedule runs from the end
  of the countdown.
- **Opening an existing project** shows the same Start / Export / Stop screen.
  Start adds new frames to the same folder.
- **Leaving while a time lapse runs** brings up a prompt:
  - **4** keeps capturing in the background
  - **8** stops it
  - **ESC** cancels

  Reopening Lapsed while a capture is running goes straight to that project.
- **Screen off:** after 60 s without a key press the backlight turns off. Any key
  turns it back on, and that key press is otherwise ignored. Capture never pauses.
- **Last photo:** the project screen shows the newest photo and live stats (photo
  count, countdown to the next shot, free space).
- **Camera orientation:** the CardputerZero's camera is mounted upside down, so
  every photo and the live preview are rotated 180° (`rpicam --rotation 180`).
- **Deleting projects:** on the Projects list, **8** asks "Delete project?" and
  shows the photo/export count and size. Only **Enter** deletes, so pressing 8
  twice can't delete by accident. Projects that are recording or exporting can't
  be deleted.
- **Viewing exports:** **7 View** on a project plays its GIF/MP4 exports
  full-screen in a loop, starting with the newest. ffmpeg decodes frames straight
  into the screen's pixel format. MP4 uses the Pi's hardware decoder (about
  29 fps for 1080p), so 24 fps exports play at full speed; 60 fps exports play
  slower. The screen stays on while a video is playing.
- **Storage safety:** capture stops by itself when less than **2 GB** is free on
  the SD card, and the stop reason is shown on the project screen.
- **Export output:** files are written into the project folder as
  `lapse_<fps>fps.gif` (320 px wide) or `lapse_<fps>fps.mp4` (1920×1080 H.264).

## How it works

One executable plays three roles:

```text
lapsed                                    LVGL user interface
lapsed --capture <project-dir>            background capture worker
lapsed --export <project-dir> gif|mp4 <fps>   background export worker
```

### Workers

The UI never touches the camera. On the device it starts the workers as
transient systemd user units (`systemd-run --user --collect`). If that isn't
available, and in the simulator, it falls back to fully detached processes
(`setsid` plus a double fork). APPLaunch kills the UI's process group
when ESC is held for 3 s; the workers live in their own session, so they survive
that. Each worker holds a `flock` on `capture.lock` / `export.lock` while it runs,
which is how the UI knows it is alive.

Progress goes into small key=value files in the project folder:

| File | Contents |
| --- | --- |
| `lapse.ini` | interval, status, frame count, last frame, next shot, stop reason |
| `export.ini` | format, fps, progress %, output file, error |
| `capture.log`, `export.log` | worker logs |
| `frame_000001.jpg` … | the photos |

### Camera

- **Intervals of 20 s or more:** one `rpicam-still` per shot, with 1 s for auto
  exposure to settle. The camera is off between shots.
- **Shorter intervals:** a continuous low-frame-rate `rpicam-vid --codec mjpeg`
  stream. The freshest frame is saved when a shot is due.

### Export

Export uses `ffmpeg`. MP4 tries the Pi's hardware `h264_v4l2m2m` encoder first,
then `libx264`, then `mpeg4`. GIF uses a two-pass palette for clean colours.

### Code layout

| Path | What lives there |
| --- | --- |
| `src/model/lapse_project.*` | intervals, project folders, state files (no LVGL) |
| `src/platform/capture_service.*` | capture worker and start/stop |
| `src/platform/export_service.*` | ffmpeg export worker |
| `src/platform/process_util.*`, `storage.*`, `jpeg_image.*`, `screen_power.*` | process helpers, free space, JPEG decode/encode, backlight |
| `src/viewmodel/base_viewmodel.*` | navigation and all UI state/actions |
| `src/view/screens/*` | Home, Projects, Interval, Project, Export |
| `src/view/widgets/navbar.*` | soft-key bar centred over keys 4–8 |
| `src/view/widgets/exit_dialog.*` | the "time lapse is running" prompt |
| `src/app/app.cpp` | key policy, screen-off timer, framebuffer detection |

## Building

### Desktop simulator (macOS)

```shell
brew install cmake ninja libpng jpeg fmt sdl2 freetype zlib ffmpeg
cmake --preset darwin-arm64
cmake --build --preset darwin-arm64-dbg
./build/darwin-arm64/Debug/lapsed
```

The simulator uses a synthetic "sunrise" camera. It stores projects in
`build/darwin-arm64/sim-documents/lapsed/` unless `LAPSED_ROOT` is set.
`LAPSED_MIN_FREE_MB=<n>` overrides the 2 GB floor, for testing the low-storage stop.

#### Scripted testing

Set `LAPSED_SIM_CONTROL=/path/to/file` and append commands to that file. They run
one per tick:

```text
key 4            press and release (esc up down left right enter, or any character)
longkey esc      press, long-press, release
shot out.png     save the screen (including overlays) as PNG
wait 2000        pause the command queue
```

### Device package (.deb) with Docker

Packaging needs Debian tooling. `docker/Dockerfile` is a Debian trixie arm64
builder. On Apple Silicon it runs natively, with no cross compiler or emulation.

```shell
colima start              # or start Docker Desktop
scripts/docker-build.sh   # -> dist/Lapsed_<version>_rev1_arm64.deb
```

`scripts/docker-build.sh shell` opens a shell in the builder.

### Install on the CardputerZero

```shell
REMOTE_USER=pi REMOTE_HOST=<device-ip> ./deploy.sh   # builds (Docker on macOS) and copies the .deb
# then on the device:
sudo apt install ./Lapsed_0.1.0_rev1_arm64.deb
systemctl --user restart APPLaunch.service           # if the icon doesn't appear (user service, no sudo)
```

The package depends on `ffmpeg` and the rpicam camera tools, which `apt` installs
if they are missing.

## Known limits / to verify on hardware

- **Backlight:** written through `/sys/class/backlight/*/brightness`, falling back
  to `sudo -n` because that file is usually root-only. If neither works, the
  screen goes black but the backlight stays on. Check this on the device.
- **Shutdown:** on the device, workers run as transient systemd user units
  (`systemd-run --user`, e.g. `lapsed-capture-202611260112`). They live outside
  APPLaunch's process tree, so restarting the launcher doesn't stop a capture
  and finished workers don't linger as `<defunct>` entries. Shutting the device
  down still stops a capture; the project then shows "Stopped by the system".
- **Short intervals:** rpicam-vid's MJPEG stream quality and Pi Zero CPU load at
  1–19 s intervals still need real-device testing.

Icon: `scripts/make_icon.py` (`uv run --with pillow scripts/make_icon.py`).
