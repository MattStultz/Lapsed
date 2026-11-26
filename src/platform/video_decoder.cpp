#include "video_decoder.h"

#include "process_util.h"

#include <cerrno>
#include <cstdlib>
#include <regex>

#include <unistd.h>

namespace platform::video {

Decoder::~Decoder() {
    close();
}

bool Decoder::open(const std::filesystem::path& file, int width, int height, bool hardware,
                   std::string* error) {
    close();
    std::string ffmpeg;
    if (!platform::proc::find_program("ffmpeg", ffmpeg)) {
        if (error) *error = "ffmpeg is not installed";
        failed_ = true;
        return false;
    }
    width_ = width;
    height_ = height;
    const std::string size = std::to_string(width) + ":" + std::to_string(height);
    // Measured on the CardputerZero (1080p H.264 -> 302x170): hardware
    // decoder 29.5 fps, software 28.7 fps, GIF 114 fps.
#if USE_DESKTOP
    hardware = false;
#endif
    hardware_ = hardware && file.extension() == ".mp4";
    std::vector<std::string> args = {ffmpeg, "-v", "error", "-nostdin"};
    if (hardware_) {
        args.insert(args.end(), {"-c:v", "h264_v4l2m2m"});
    }
    // Fit inside the target and pad to exactly width x height so every frame
    // has a fixed size.
    args.insert(args.end(), {
        "-i", file.string(),
        "-vf", "scale=" + size + ":force_original_aspect_ratio=decrease:flags=fast_bilinear,pad=" + size +
                   ":(ow-iw)/2:(oh-ih)/2:black",
        "-an", "-f", "rawvideo", "-pix_fmt", "bgra", "pipe:1",
    });
    pid_ = platform::proc::spawn_with_stdout_pipe(args, fd_);
    if (pid_ <= 0) {
        if (error) *error = "could not start ffmpeg";
        failed_ = true;
        return false;
    }
    const size_t frame_bytes = static_cast<size_t>(width) * height * 4;
    pending_.assign(frame_bytes, 0);
    frame_.assign(frame_bytes, 0);
    filled_ = 0;
    ended_ = false;
    failed_ = false;
    frames_decoded_ = 0;
    return true;
}

void Decoder::close() {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
    if (pid_ > 0) {
        platform::proc::terminate_and_reap(pid_, 500);
        pid_ = -1;
    }
}

bool Decoder::poll_frame() {
    if (fd_ < 0 || ended_) {
        return false;
    }
    while (filled_ < pending_.size()) {
        const ssize_t n = ::read(fd_, pending_.data() + filled_, pending_.size() - filled_);
        if (n > 0) {
            filled_ += static_cast<size_t>(n);
            continue;
        }
        if (n == 0) {  // EOF: file finished (or ffmpeg failed)
            ended_ = true;
            failed_ = frames_decoded_ == 0;
            close();
            return false;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
            return false;  // nothing more yet; try again next tick
        }
        ended_ = true;
        failed_ = true;
        close();
        return false;
    }
    frame_.swap(pending_);
    filled_ = 0;
    ++frames_decoded_;
    return true;
}

int frame_rate_for(const std::filesystem::path& file, int fallback) {
    static const std::regex pattern(R"(_(\d+)fps\.)");
    std::smatch match;
    const std::string name = file.filename().string();
    if (std::regex_search(name, match, pattern)) {
        const int fps = std::atoi(match[1].str().c_str());
        if (fps >= 1 && fps <= 60) {
            return fps;
        }
    }
    return fallback;
}

}  // namespace platform::video
