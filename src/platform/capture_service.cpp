#include "capture_service.h"

#include "jpeg_image.h"
#include "lapse_project.h"
#include "process_util.h"
#include "storage.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <memory>
#include <thread>
#include <vector>

#include <poll.h>
#include <signal.h>
#include <unistd.h>

namespace platform::capture {
namespace fs = std::filesystem;

namespace {

volatile int g_stop_requested = 0;

void handle_stop_signal(int) {
    g_stop_requested = 1;
}

void install_signal_handlers() {
    struct sigaction action {};
    action.sa_handler = handle_stop_signal;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;  // no SA_RESTART: let poll()/sleep wake up
    sigaction(SIGTERM, &action, nullptr);
    sigaction(SIGINT, &action, nullptr);
    signal(SIGHUP, SIG_IGN);
    signal(SIGPIPE, SIG_IGN);
}

int64_t now_seconds() {
    return static_cast<int64_t>(std::time(nullptr));
}

void log_line(const char* format, const std::string& detail = {}) {
    char stamp[32] = {};
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_r(&now, &local);
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &local);
    std::fprintf(stderr, "[%s] ", stamp);
    std::fprintf(stderr, format, detail.c_str());
    std::fprintf(stderr, "\n");
    std::fflush(stderr);
}

bool file_has_data(const fs::path& file) {
    std::error_code ec;
    return fs::is_regular_file(file, ec) && fs::file_size(file, ec) > 0;
}

// ---------------------------------------------------------------------------
// Camera backends
// ---------------------------------------------------------------------------

// The CardputerZero's camera module is mounted upside down relative to how
// the device is held, so every capture (stills, stream and live preview) is
// rotated 180 degrees by the sensor.
constexpr const char* kCameraRotation = "180";

class Camera {
public:
    virtual ~Camera() = default;
    // Waits up to `timeout_ms`; streaming backends use the time to drain
    // their pipe, still backends simply sleep.
    virtual void idle(int timeout_ms) {
        std::this_thread::sleep_for(std::chrono::milliseconds(timeout_ms));
    }
    virtual bool capture(const fs::path& out, std::string& error) = 0;
    virtual const char* name() const = 0;
};

#if USE_DESKTOP
// Desktop simulator: renders a synthetic "sunrise" scene so the whole capture,
// preview and export flow can be exercised without a camera.
class SimulatedCamera final : public Camera {
public:
    SimulatedCamera(int width = kFrameWidth, int height = kFrameHeight, double step = 0.035)
        : width_(width), height_(height), step_(step) {}

    bool capture(const fs::path& out, std::string& error) override {
        const int w = width_;
        const int h = height_;
        std::vector<uint8_t> rgb(static_cast<size_t>(w) * h * 3);
        const double t = std::fmod(frame_ * step_, 1.0);  // 0..1 through the "day"
        const double sun_x = 0.1 + 0.8 * t;
        const double sun_y = 0.75 - 0.55 * std::sin(t * M_PI);
        const double light = std::sin(t * M_PI);
        for (int y = 0; y < h; ++y) {
            const double fy = static_cast<double>(y) / h;
            for (int x = 0; x < w; ++x) {
                const double fx = static_cast<double>(x) / w;
                uint8_t* p = rgb.data() + (static_cast<size_t>(y) * w + x) * 3;
                double r, g, b;
                if (fy > 0.78) {  // ground
                    const double shade = 0.25 + 0.5 * light;
                    r = 40 * shade; g = 110 * shade; b = 45 * shade;
                } else {          // sky gradient that brightens toward noon
                    r = 20 + 200 * light * (1.0 - fy * 0.6) + 60 * (1.0 - light) * (fy);
                    g = 30 + 170 * light * (1.0 - fy * 0.4);
                    b = 70 + 170 * light;
                }
                const double dx = (fx - sun_x) * 16.0 / 9.0;
                const double dy = fy - sun_y;
                const double d = std::sqrt(dx * dx + dy * dy);
                if (d < 0.06 && fy <= 0.78) {
                    r = 255; g = 220 + 30 * light; b = 120;
                } else if (d < 0.12 && fy <= 0.78) {
                    const double glow = (0.12 - d) / 0.06;
                    r += 80 * glow; g += 60 * glow;
                }
                p[0] = static_cast<uint8_t>(std::clamp(r, 0.0, 255.0));
                p[1] = static_cast<uint8_t>(std::clamp(g, 0.0, 255.0));
                p[2] = static_cast<uint8_t>(std::clamp(b, 0.0, 255.0));
            }
        }
        ++frame_;
        return platform::jpeg::write_rgb888(out, rgb.data(), w, h, 85, &error);
    }
    const char* name() const override { return "simulated camera"; }

private:
    int width_;
    int height_;
    double step_;
    int frame_{0};
};
#endif

// One `rpicam-still` invocation per frame: the camera is powered down between
// shots, which suits long intervals.
class StillCamera final : public Camera {
public:
    explicit StillCamera(std::string program) : program_(std::move(program)) {}

    bool capture(const fs::path& out, std::string& error) override {
        const std::vector<std::string> args = {
            program_, "-n", "--rotation", kCameraRotation,
            "-t", "1000",  // give auto exposure / white balance a second to settle
            "--width", std::to_string(kFrameWidth),
            "--height", std::to_string(kFrameHeight),
            "-q", "90",
            "-o", out.string(),
        };
        const int rc = platform::proc::run_command(args, 30000, &g_stop_requested);
        if (rc != 0 || !file_has_data(out)) {
            error = g_stop_requested ? "stopped" : "rpicam-still failed (exit " + std::to_string(rc) + ")";
            return false;
        }
        return true;
    }
    const char* name() const override { return "rpicam-still"; }

private:
    std::string program_;
};

// A continuous low-frame-rate MJPEG stream from `rpicam-vid`; frames are cut
// out of the stream and the freshest one is saved when a shot is due. Used for
// short intervals where restarting the camera per shot would be too slow.
class StreamCamera final : public Camera {
public:
    StreamCamera(std::string program, int framerate, int width = kFrameWidth,
                 int height = kFrameHeight, int quality = 90)
        : program_(std::move(program)),
          framerate_(framerate),
          width_(width),
          height_(height),
          quality_(quality) {}

    // Most recent complete JPEG from the stream and how many have been seen.
    const std::vector<uint8_t>& latest_frame() const { return latest_; }
    uint64_t frames_seen() const { return frames_seen_; }

    ~StreamCamera() override { close_stream(); }

    void idle(int timeout_ms) override {
        if (!ensure_stream()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(timeout_ms));
            return;
        }
        pump(timeout_ms);
    }

    bool capture(const fs::path& out, std::string& error) override {
        if (!ensure_stream()) {
            error = "could not start rpicam-vid";
            return false;
        }
        // Wait for a frame produced after the shot became due.
        const auto requested = std::chrono::steady_clock::now();
        const auto deadline = requested + std::chrono::seconds(6);
        while (!g_stop_requested && std::chrono::steady_clock::now() < deadline) {
            if (!latest_.empty() && latest_at_ >= requested - std::chrono::milliseconds(600)) {
                std::ofstream file(out, std::ios::binary | std::ios::trunc);
                file.write(reinterpret_cast<const char*>(latest_.data()),
                           static_cast<std::streamsize>(latest_.size()));
                file.close();
                if (!file || !file_has_data(out)) {
                    error = "could not write frame";
                    return false;
                }
                return true;
            }
            pump(100);
            if (pid_ <= 0) {
                break;
            }
        }
        error = g_stop_requested ? "stopped" : "no frame from rpicam-vid";
        return false;
    }

    const char* name() const override { return "rpicam-vid (mjpeg)"; }

private:
    bool ensure_stream() {
        if (pid_ > 0) {
            int exit_code = 0;
            if (!platform::proc::try_reap(pid_, exit_code)) {
                return true;
            }
            log_line("rpicam-vid exited (%s); restarting", std::to_string(exit_code));
            close_stream(/*already_reaped=*/true);
        }
        const auto now = std::chrono::steady_clock::now();
        if (now < retry_after_) {
            return false;
        }
        const std::vector<std::string> args = {
            program_, "-n", "--rotation", kCameraRotation, "-t", "0",
            "--codec", "mjpeg",
            "--width", std::to_string(width_),
            "--height", std::to_string(height_),
            "--framerate", std::to_string(framerate_),
            "-q", std::to_string(quality_),
            "-o", "-",
        };
        pid_ = platform::proc::spawn_with_stdout_pipe(args, fd_);
        if (pid_ <= 0) {
            retry_after_ = now + std::chrono::seconds(3);
            return false;
        }
        buffer_.clear();
        return true;
    }

    void close_stream(bool already_reaped = false) {
        if (fd_ >= 0) {
            ::close(fd_);
            fd_ = -1;
        }
        if (pid_ > 0 && !already_reaped) {
            platform::proc::terminate_and_reap(pid_, 2000);
        }
        pid_ = -1;
        retry_after_ = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    }

    void pump(int timeout_ms) {
        if (fd_ < 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(timeout_ms));
            return;
        }
        pollfd pfd{fd_, POLLIN, 0};
        if (poll(&pfd, 1, timeout_ms) <= 0) {
            return;
        }
        uint8_t chunk[64 * 1024];
        while (true) {
            const ssize_t n = ::read(fd_, chunk, sizeof(chunk));
            if (n > 0) {
                buffer_.insert(buffer_.end(), chunk, chunk + n);
                continue;
            }
            if (n == 0) {  // EOF: rpicam-vid went away
                close_stream();
            }
            break;
        }
        extract_frames();
    }

    // MJPEG frames are back-to-back JPEGs: FFD8 ... FFD9. Entropy-coded data
    // byte-stuffs 0xFF, so an FFD9 marker only appears at a frame's end.
    void extract_frames() {
        size_t start = 0;
        while (true) {
            const size_t soi = find_marker(start, 0xD8);
            if (soi == npos) {
                break;
            }
            const size_t eoi = find_marker(soi + 2, 0xD9);
            if (eoi == npos) {
                start = soi;
                break;
            }
            latest_.assign(buffer_.begin() + static_cast<long>(soi), buffer_.begin() + static_cast<long>(eoi + 2));
            latest_at_ = std::chrono::steady_clock::now();
            ++frames_seen_;
            start = eoi + 2;
        }
        if (start > 0) {
            buffer_.erase(buffer_.begin(), buffer_.begin() + static_cast<long>(std::min(start, buffer_.size())));
        }
        if (buffer_.size() > 32u * 1024u * 1024u) {  // corrupt stream guard
            buffer_.clear();
        }
    }

    static constexpr size_t npos = static_cast<size_t>(-1);

    size_t find_marker(size_t from, uint8_t marker) const {
        for (size_t i = from; i + 1 < buffer_.size(); ++i) {
            if (buffer_[i] == 0xFF && buffer_[i + 1] == marker) {
                return i;
            }
        }
        return npos;
    }

    std::string program_;
    int framerate_;
    int width_;
    int height_;
    int quality_;
    uint64_t frames_seen_{0};
    int pid_{-1};
    int fd_{-1};
    std::vector<uint8_t> buffer_;
    std::vector<uint8_t> latest_;
    std::chrono::steady_clock::time_point latest_at_{};
    std::chrono::steady_clock::time_point retry_after_{};
};

// Every start waits this long before the first photo so the user can
// position the camera.
constexpr int64_t kStartCountdownSeconds = 10;

// Intervals shorter than this use the continuous stream backend.
constexpr int64_t kStreamIntervalThreshold = 20;

std::unique_ptr<Camera> make_camera(int64_t interval_seconds, std::string& error) {
#if USE_DESKTOP
    (void)interval_seconds;
    (void)error;
    return std::make_unique<SimulatedCamera>();
#else
    std::string program;
    if (interval_seconds < kStreamIntervalThreshold) {
        if (platform::proc::find_program("rpicam-vid", program) ||
            platform::proc::find_program("libcamera-vid", program)) {
            const int framerate = interval_seconds <= 2 ? 4 : (interval_seconds <= 5 ? 2 : 1);
            return std::make_unique<StreamCamera>(program, framerate);
        }
    }
    if (platform::proc::find_program("rpicam-still", program) ||
        platform::proc::find_program("libcamera-still", program)) {
        return std::make_unique<StillCamera>(program);
    }
    error = "rpicam-still not found (install rpicam-apps)";
    return nullptr;
#endif
}

// Live view shown under the start countdown so the camera can be aimed.
constexpr int kPreviewWidth = 640;
constexpr int kPreviewHeight = 360;
constexpr auto kPreviewWriteEvery = std::chrono::milliseconds(180);

bool write_file_atomic(const fs::path& out, const std::vector<uint8_t>& bytes) {
    const fs::path temp = out.string() + ".tmp";
    {
        std::ofstream file(temp, std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!file) {
            return false;
        }
    }
    std::error_code ec;
    fs::rename(temp, out, ec);
    return !ec;
}

// Keeps <dir>/preview.jpg fresh until `until` (epoch seconds), then releases
// the camera and removes the preview.
void run_countdown_preview(const fs::path& dir, int64_t until) {
    const fs::path out = dir / model::kPreviewFile;
#if USE_DESKTOP
    SimulatedCamera camera(kPreviewWidth, kPreviewHeight, 0.01);
    const fs::path temp = out.string() + ".tmp";
    while (!g_stop_requested && now_seconds() < until) {
        std::string error;
        if (camera.capture(temp, error)) {
            std::error_code ec;
            fs::rename(temp, out, ec);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
#else
    std::string program;
    if (!platform::proc::find_program("rpicam-vid", program) &&
        !platform::proc::find_program("libcamera-vid", program)) {
        while (!g_stop_requested && now_seconds() < until) {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
        return;
    }
    {
        StreamCamera stream(program, 8, kPreviewWidth, kPreviewHeight, 80);
        uint64_t written = 0;
        auto last_write = std::chrono::steady_clock::now() - kPreviewWriteEvery;
        while (!g_stop_requested && now_seconds() < until) {
            stream.idle(100);
            const auto now = std::chrono::steady_clock::now();
            if (stream.frames_seen() != written && now - last_write >= kPreviewWriteEvery) {
                written = stream.frames_seen();
                last_write = now;
                write_file_atomic(out, stream.latest_frame());
            }
        }
    }  // stream destructor stops rpicam-vid and frees the camera
#endif
    std::error_code ec;
    fs::remove(out, ec);
}

class PidFile {
public:
    explicit PidFile(fs::path path) : path_(std::move(path)) {
        std::ofstream out(path_, std::ios::trunc);
        out << getpid() << '\n';
    }
    ~PidFile() {
        std::error_code ec;
        fs::remove(path_, ec);
    }

private:
    fs::path path_;
};

int read_pid(const fs::path& dir) {
    std::ifstream in(dir / model::kCapturePid);
    int pid = 0;
    in >> pid;
    return pid;
}

}  // namespace

bool is_running(const fs::path& dir) {
    return platform::proc::is_locked(dir / model::kCaptureLock);
}

bool start(const fs::path& dir, std::string* error) {
    if (is_running(dir)) {
        return true;
    }
    model::ProjectState state;
    if (!model::load_project_state(dir, state, error)) {
        return false;
    }
    const std::string self = platform::proc::self_executable_path();
    if (self.empty()) {
        if (error) *error = "cannot locate lapsed executable";
        return false;
    }
    if (!platform::proc::spawn_detached({self, "--capture", dir.string()}, dir / model::kCaptureLog, error,
                                        "lapsed-capture-" + dir.filename().string())) {
        return false;
    }
    // Wait briefly for the worker to take its lock so the UI flips to
    // "recording" immediately.
    for (int i = 0; i < 40; ++i) {
        if (is_running(dir)) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    if (error) *error = "capture worker did not start (see capture.log)";
    return false;
}

bool stop(const fs::path& dir, int timeout_ms) {
    if (!is_running(dir)) {
        return true;
    }
    // Tell the worker this stop is intentional (vs. systemd stopping it).
    std::ofstream(dir / model::kStopRequest, std::ios::trunc).close();
    const int pid = read_pid(dir);
    if (pid > 0) {
        kill(pid, SIGTERM);
    }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    while (std::chrono::steady_clock::now() < deadline) {
        if (!is_running(dir)) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    if (pid > 0) {
        kill(pid, SIGKILL);
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    // The worker could not record its own shutdown; do it for it.
    model::ProjectState state;
    if (model::load_project_state(dir, state)) {
        state.status = model::CaptureStatus::Stopped;
        state.next_capture = 0;
        model::save_project_state(dir, state);
    }
    return !is_running(dir);
}

fs::path find_running_project(const fs::path& root) {
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(root, ec)) {
        if (entry.is_directory(ec) && is_running(entry.path())) {
            return entry.path();
        }
    }
    return {};
}

int run_worker(const fs::path& dir) {
    install_signal_handlers();

    const int lock_fd = platform::proc::try_lock_exclusive(dir / model::kCaptureLock);
    if (lock_fd < 0) {
        log_line("capture already running for %s", dir.string());
        return 2;
    }
    PidFile pid_file(dir / model::kCapturePid);
    std::error_code stale;
    fs::remove(dir / model::kStopRequest, stale);

    model::ProjectState state;
    std::string error;
    if (!model::load_project_state(dir, state, &error)) {
        log_line("cannot load project state: %s", error);
        close(lock_fd);
        return 1;
    }

    const int64_t interval = std::max<int64_t>(1, state.interval.seconds());
    int next_index = model::highest_frame_index(dir) + 1;
    state.frames = model::count_frames(dir);
    state.status = model::CaptureStatus::Running;
    state.run_started = now_seconds();
    state.countdown_until = state.run_started + kStartCountdownSeconds;
    state.next_capture = state.countdown_until;
    state.message.clear();
    model::save_project_state(dir, state);
    log_line("capture started: every %s", state.interval.describe());

    auto camera = make_camera(interval, error);
    if (!camera) {
        state.status = model::CaptureStatus::Stopped;
        state.next_capture = 0;
        state.message = error;
        model::save_project_state(dir, state);
        log_line("%s", error);
        close(lock_fd);
        return 1;
    }
    log_line("camera backend: %s", camera->name());

    const int64_t min_free = platform::storage::minimum_free_bytes();
    const fs::path temp_frame = dir / ".frame.jpg.tmp";
    int consecutive_failures = 0;
    // The schedule grid starts when the countdown ends.
    const int64_t first_due = state.countdown_until;
    int64_t due = first_due;

    // Live preview while counting down. Streaming backends need ~2 s to warm
    // up the full-resolution stream, so hand the camera over a bit early.
    const int64_t preview_until = first_due - (interval < kStreamIntervalThreshold ? 2 : 0);
    if (now_seconds() < preview_until) {
        log_line("live preview until countdown ends%s");
        run_countdown_preview(dir, preview_until);
    }

    while (!g_stop_requested) {
        // Wait for the next slot (streaming cameras keep draining meanwhile).
        while (!g_stop_requested && now_seconds() < due) {
            const int64_t remaining_ms = (due - now_seconds()) * 1000;
            camera->idle(static_cast<int>(std::clamp<int64_t>(remaining_ms, 50, 250)));
        }
        if (g_stop_requested) {
            break;
        }

        const int64_t free = platform::storage::free_bytes(dir);
        if (free >= 0 && free < min_free) {
            state.message = "Stopped: less than " + model::format_bytes(min_free) + " free";
            log_line("%s", state.message);
            break;
        }

        std::string capture_error;
        if (camera->capture(temp_frame, capture_error)) {
            const std::string name = model::frame_file_name(next_index);
            std::error_code ec;
            fs::rename(temp_frame, dir / name, ec);
            if (!ec) {
                ++next_index;
                ++state.frames;
                state.last_frame = name;
                state.last_capture = now_seconds();
                state.message.clear();
                consecutive_failures = 0;
            } else {
                capture_error = "rename failed: " + ec.message();
            }
        }
        if (!capture_error.empty() && !g_stop_requested) {
            ++consecutive_failures;
            state.message = "Camera error: " + capture_error;
            log_line("capture failed: %s", capture_error);
            if (consecutive_failures >= 10) {
                state.message = "Stopped: camera failed 10 times in a row";
                break;
            }
        }

        // Next slot on the original grid; skip any slots we already missed.
        const int64_t now = now_seconds();
        const int64_t slots = (now - first_due) / interval + 1;
        due = first_due + slots * interval;
        state.next_capture = due;
        model::save_project_state(dir, state);
    }

    camera.reset();
    std::error_code ec;
    fs::remove(temp_frame, ec);
    if (g_stop_requested && !fs::exists(dir / model::kStopRequest, ec)) {
        // SIGTERM that did not come from the Lapsed UI: launcher restart,
        // shutdown, or `systemctl stop APPLaunch`.
        state.message = "Stopped by the system (restart or shutdown)";
    }
    fs::remove(dir / model::kStopRequest, ec);
    state.status = model::CaptureStatus::Stopped;
    state.next_capture = 0;
    model::save_project_state(dir, state);
    log_line("capture stopped (%s frames)", std::to_string(state.frames));
    close(lock_fd);
    return 0;
}

}  // namespace platform::capture
