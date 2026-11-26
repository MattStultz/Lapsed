/*
 * GIF / MP4 export via ffmpeg, run as a detached `lapsed --export` worker so a
 * long encode survives the UI exiting. Progress is written to export.ini.
 */

#pragma once

#include "lapse_project.h"

#include <filesystem>
#include <string>

namespace platform::exporter {

constexpr int kGifWidth = 320;

bool is_running(const std::filesystem::path& dir);

bool start(const std::filesystem::path& dir,
           model::ExportFormat format,
           int fps,
           std::string* error = nullptr);

// Output file name for an export, e.g. "lapse_24fps.mp4".
std::string output_name(model::ExportFormat format, int fps);

// Entry point for `lapsed --export <dir> <gif|mp4> <fps>`.
int run_worker(const std::filesystem::path& dir, const std::string& format_code, int fps);

}  // namespace platform::exporter
