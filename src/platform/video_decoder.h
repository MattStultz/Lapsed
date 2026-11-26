/*
 * Plays exported GIF/MP4 files in the app by running ffmpeg and reading raw
 * frames from its stdout. ffmpeg scales and letterboxes each frame to the
 * requested size and emits BGRA, which is exactly LVGL's ARGB8888 layout, so
 * frames can be shown without any conversion.
 */

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace platform::video {

class Decoder {
public:
    Decoder() = default;
    ~Decoder();

    Decoder(const Decoder&) = delete;
    Decoder& operator=(const Decoder&) = delete;

    // Starts decoding `file` into width x height frames. Restarts if already
    // open. `hardware` uses the Pi's H.264 decoder for MP4 (device builds only).
    bool open(const std::filesystem::path& file, int width, int height, bool hardware = true,
              std::string* error = nullptr);
    bool using_hardware() const { return hardware_; }
    void close();
    bool is_open() const { return pid_ > 0; }

    // Non-blocking: pulls whatever ffmpeg has produced. Returns true when a
    // complete new frame is in frame(). Sets ended() once the file is done.
    bool poll_frame();
    const std::vector<uint8_t>& frame() const { return frame_; }
    bool ended() const { return ended_; }
    bool failed() const { return failed_; }
    int frames_decoded() const { return frames_decoded_; }

private:
    int pid_{-1};
    int fd_{-1};
    int width_{0};
    int height_{0};
    size_t filled_{0};
    std::vector<uint8_t> pending_;
    std::vector<uint8_t> frame_;
    bool ended_{false};
    bool failed_{false};
    bool hardware_{false};
    int frames_decoded_{0};
};

// Playback rate for an export, parsed from its "lapse_<fps>fps.*" name.
int frame_rate_for(const std::filesystem::path& file, int fallback = 10);

}  // namespace platform::video
