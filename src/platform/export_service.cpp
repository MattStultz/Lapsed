#include "export_service.h"

#include "process_util.h"

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <thread>
#include <vector>

#include <poll.h>
#include <signal.h>
#include <unistd.h>

namespace platform::exporter {
namespace fs = std::filesystem;

namespace {

volatile int g_cancel = 0;

void handle_cancel(int) {
    g_cancel = 1;
}

void log_line(const std::string& text) {
    char stamp[32] = {};
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_r(&now, &local);
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &local);
    std::fprintf(stderr, "[%s] %s\n", stamp, text.c_str());
    std::fflush(stderr);
}

struct EncoderAttempt {
    const char* label;
    std::vector<std::string> codec_args;
};

std::vector<EncoderAttempt> mp4_attempts() {
    std::vector<EncoderAttempt> attempts;
#if !USE_DESKTOP
    // The Pi's hardware H.264 encoder: fast, and keeps the CPU free.
    attempts.push_back({"h264_v4l2m2m", {"-c:v", "h264_v4l2m2m", "-b:v", "12M", "-pix_fmt", "yuv420p"}});
#endif
    attempts.push_back({"libx264", {"-c:v", "libx264", "-preset", "veryfast", "-crf", "20", "-pix_fmt", "yuv420p"}});
    attempts.push_back({"mpeg4", {"-c:v", "mpeg4", "-q:v", "3", "-pix_fmt", "yuv420p"}});
    return attempts;
}

// Runs ffmpeg, translating its `-progress` output into export.ini updates.
int run_ffmpeg(const std::vector<std::string>& args,
               const fs::path& dir,
               model::ExportState& state,
               int total_frames) {
    std::string command_line;
    for (const auto& arg : args) {
        command_line += arg + " ";
    }
    log_line("running: " + command_line);

    int out_fd = -1;
    const int pid = platform::proc::spawn_with_stdout_pipe(args, out_fd);
    if (pid <= 0) {
        return -1;
    }
    std::string pending;
    int last_saved = -1;
    while (true) {
        if (g_cancel) {
            platform::proc::terminate_and_reap(pid, 2000);
            close(out_fd);
            return -2;
        }
        pollfd pfd{out_fd, POLLIN, 0};
        if (poll(&pfd, 1, 200) > 0) {
            char chunk[4096];
            ssize_t n = 0;
            while ((n = read(out_fd, chunk, sizeof(chunk))) > 0) {
                pending.append(chunk, static_cast<size_t>(n));
            }
            size_t newline = 0;
            while ((newline = pending.find('\n')) != std::string::npos) {
                const std::string line = pending.substr(0, newline);
                pending.erase(0, newline + 1);
                if (line.rfind("frame=", 0) == 0 && total_frames > 0) {
                    const int frame = std::atoi(line.c_str() + 6);
                    state.progress = std::clamp(frame * 100 / total_frames, 0, 99);
                    if (state.progress != last_saved) {
                        last_saved = state.progress;
                        model::save_export_state(dir, state);
                    }
                }
            }
        }
        int exit_code = 0;
        if (platform::proc::try_reap(pid, exit_code)) {
            close(out_fd);
            return exit_code;
        }
    }
}

}  // namespace

bool is_running(const fs::path& dir) {
    return platform::proc::is_locked(dir / model::kExportLock);
}

std::string output_name(model::ExportFormat format, int fps) {
    return "lapse_" + std::to_string(fps) + "fps." + model::export_format_code(format);
}

bool start(const fs::path& dir, model::ExportFormat format, int fps, std::string* error) {
    if (is_running(dir)) {
        if (error) *error = "an export is already running";
        return false;
    }
    // Mark it running right away so the UI shows progress before the worker
    // gets going.
    model::ExportState state;
    state.status = model::ExportStatus::Running;
    state.format = format;
    state.fps = fps;
    state.output = output_name(format, fps);
    model::save_export_state(dir, state);

    const std::string self = platform::proc::self_executable_path();
    if (self.empty() ||
        !platform::proc::spawn_detached(
            {self, "--export", dir.string(), model::export_format_code(format), std::to_string(fps)},
            dir / model::kExportLog,
            error,
            "lapsed-export-" + dir.filename().string())) {
        state.status = model::ExportStatus::Failed;
        state.message = "could not start export";
        model::save_export_state(dir, state);
        return false;
    }
    return true;
}

int run_worker(const fs::path& dir, const std::string& format_code, int fps) {
    struct sigaction action {};
    action.sa_handler = handle_cancel;
    sigemptyset(&action.sa_mask);
    sigaction(SIGTERM, &action, nullptr);
    sigaction(SIGINT, &action, nullptr);
    signal(SIGHUP, SIG_IGN);
    signal(SIGPIPE, SIG_IGN);

    const int lock_fd = platform::proc::try_lock_exclusive(dir / model::kExportLock);
    if (lock_fd < 0) {
        log_line("export already running");
        return 2;
    }

    model::ExportState state;
    state.status = model::ExportStatus::Running;
    if (!model::parse_export_format(format_code, state.format)) {
        state.format = model::ExportFormat::Mp4;
    }
    state.fps = std::clamp(fps, 1, 60);
    state.output = output_name(state.format, state.fps);
    model::save_export_state(dir, state);

    auto fail = [&](const std::string& message) {
        state.status = model::ExportStatus::Failed;
        state.message = message;
        model::save_export_state(dir, state);
        log_line("export failed: " + message);
        close(lock_fd);
        return 1;
    };

    const int total = model::count_frames(dir);
    if (total == 0) {
        return fail("no frames to export");
    }
    std::string ffmpeg;
    if (!platform::proc::find_program("ffmpeg", ffmpeg)) {
        return fail("ffmpeg is not installed");
    }

    const fs::path output = dir / state.output;
    const fs::path temp_output =
        dir / (std::string(".export_tmp.") + model::export_format_code(state.format));
    const std::string pattern = (dir / "frame_*.jpg").string();
    const std::vector<std::string> input_args = {
        ffmpeg, "-y", "-hide_banner", "-loglevel", "error",
        "-nostats", "-progress", "pipe:1",
        "-framerate", std::to_string(state.fps),
        "-pattern_type", "glob", "-i", pattern,
    };

    std::vector<EncoderAttempt> attempts;
    if (state.format == model::ExportFormat::Gif) {
        const std::string filter =
            "scale=" + std::to_string(kGifWidth) +
            ":-1:flags=lanczos,split[a][b];[a]palettegen=stats_mode=diff[p];"
            "[b][p]paletteuse=dither=bayer:bayer_scale=4";
        attempts.push_back({"gif", {"-vf", filter, "-loop", "0", "-f", "gif"}});
    } else {
        for (auto attempt : mp4_attempts()) {
            attempt.codec_args.insert(attempt.codec_args.end(),
                                      {"-vf", "scale=trunc(iw/2)*2:trunc(ih/2)*2",
                                       "-an", "-movflags", "+faststart", "-f", "mp4"});
            attempts.push_back(attempt);
        }
    }

    for (const auto& attempt : attempts) {
        std::vector<std::string> args = input_args;
        args.insert(args.end(), attempt.codec_args.begin(), attempt.codec_args.end());
        args.push_back(temp_output.string());
        state.progress = 0;
        model::save_export_state(dir, state);

        const int rc = run_ffmpeg(args, dir, state, total);
        if (rc == -2) {
            std::error_code ec;
            fs::remove(temp_output, ec);
            return fail("export cancelled");
        }
        std::error_code ec;
        if (rc == 0 && fs::file_size(temp_output, ec) > 0) {
            fs::rename(temp_output, output, ec);
            if (ec) {
                return fail("could not save " + state.output);
            }
            state.status = model::ExportStatus::Done;
            state.progress = 100;
            state.message.clear();
            model::save_export_state(dir, state);
            log_line("export done with " + std::string(attempt.label) + ": " + output.string());
            close(lock_fd);
            return 0;
        }
        log_line(std::string("encoder ") + attempt.label + " failed (exit " + std::to_string(rc) + ")");
        fs::remove(temp_output, ec);
    }
    return fail("ffmpeg failed (see export.log)");
}

}  // namespace platform::exporter
