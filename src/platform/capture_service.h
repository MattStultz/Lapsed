/*
 * Time lapse capture: UI-side control plus the detached worker.
 *
 * The UI never talks to the camera. `start()` re-executes this binary as
 * `lapsed --capture <dir>` in its own session, so capture keeps running when
 * the UI exits (or when APPLaunch kills the UI's process group after a long
 * ESC hold). The worker holds `capture.lock` for as long as it runs and keeps
 * `lapse.ini` up to date; the UI polls that file.
 */

#pragma once

#include <filesystem>
#include <string>

namespace platform::capture {

// Captures are 1920x1080 JPEGs.
constexpr int kFrameWidth = 1920;
constexpr int kFrameHeight = 1080;

bool is_running(const std::filesystem::path& dir);

// Starts the background worker for an existing project folder (lapse.ini must
// exist). No-op success if it is already running.
bool start(const std::filesystem::path& dir, std::string* error = nullptr);

// Asks the worker to stop and waits up to `timeout_ms` for it to exit.
bool stop(const std::filesystem::path& dir, int timeout_ms = 8000);

// The project currently being captured anywhere under `root`, or empty.
std::filesystem::path find_running_project(const std::filesystem::path& root);

// Entry point for `lapsed --capture <dir>`. Returns the process exit code.
int run_worker(const std::filesystem::path& dir);

}  // namespace platform::capture
