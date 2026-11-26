/*
 * Lapsed — time lapse project model.
 *
 * Plain C++17 (no LVGL) so it is shared by the UI and by the detached
 * capture/export worker processes. All state lives in small key=value files
 * inside each project folder:
 *
 *   ~/Documents/lapsed/<YYYYMMDDhhmm>/
 *     lapse.ini         interval, status, frame count, last frame (ProjectState)
 *     export.ini        last/current export job (ExportState)
 *     capture.lock      flock()-held by a live capture worker
 *     export.lock       flock()-held by a live export worker
 *     frame_000001.jpg  captured frames, numbered from 1
 */

#pragma once

#include <cstdint>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

namespace model {

enum class IntervalUnit : int {
    Seconds = 0,
    Minutes = 1,
    Hours   = 2,
    Days    = 3,
};

constexpr int kIntervalUnitCount = 4;
constexpr int kIntervalMin = 1;
constexpr int kIntervalMax = 999;

const char* unit_label(IntervalUnit unit, bool plural);
const char* unit_code(IntervalUnit unit);
bool parse_unit_code(const std::string& code, IntervalUnit& unit);

struct Interval {
    int value{10};
    IntervalUnit unit{IntervalUnit::Seconds};

    int64_t seconds() const;
    std::string describe() const;  // "10 seconds", "1 minute"
};

enum class CaptureStatus {
    Stopped,
    Running,
};

struct ProjectState {
    Interval interval;
    CaptureStatus status{CaptureStatus::Stopped};
    int frames{0};
    std::string last_frame;      // file name inside the project folder
    int64_t created{0};          // epoch seconds
    int64_t run_started{0};      // epoch seconds, current/last run
    int64_t countdown_until{0};  // epoch seconds; first photo of this run is taken then
    int64_t last_capture{0};     // epoch seconds
    int64_t next_capture{0};     // epoch seconds, 0 when unknown
    std::string message;         // last stop reason / error, empty if none
};

enum class ExportFormat {
    Gif,
    Mp4,
};

const char* export_format_code(ExportFormat format);   // "gif" / "mp4"
const char* export_format_label(ExportFormat format);  // "GIF" / "MP4"
bool parse_export_format(const std::string& code, ExportFormat& format);

enum class ExportStatus {
    None,
    Running,
    Done,
    Failed,
};

struct ExportState {
    ExportStatus status{ExportStatus::None};
    ExportFormat format{ExportFormat::Mp4};
    int fps{24};
    int progress{0};       // 0..100
    std::string output;    // file name inside the project folder
    std::string message;
};

// File names inside a project folder.
inline constexpr const char* kStateFile = "lapse.ini";
inline constexpr const char* kExportFile = "export.ini";
inline constexpr const char* kCaptureLock = "capture.lock";
inline constexpr const char* kCapturePid = "capture.pid";
inline constexpr const char* kPreviewFile = "preview.jpg";  // live view during the start countdown
inline constexpr const char* kStopRequest = "stop.request";  // written by the UI before it stops a worker
inline constexpr const char* kExportLock = "export.lock";
inline constexpr const char* kCaptureLog = "capture.log";
inline constexpr const char* kExportLog = "export.log";

bool load_project_state(const std::filesystem::path& dir, ProjectState& state, std::string* error = nullptr);
bool save_project_state(const std::filesystem::path& dir, const ProjectState& state, std::string* error = nullptr);
bool load_export_state(const std::filesystem::path& dir, ExportState& state, std::string* error = nullptr);
bool save_export_state(const std::filesystem::path& dir, const ExportState& state, std::string* error = nullptr);

// Root folder that holds all projects: $LAPSED_ROOT, else ~/Documents/lapsed
// (desktop simulator builds default to a folder inside the build tree).
std::filesystem::path projects_root();

// "YYYYMMDDhhmm" in local time.
std::string timestamp_folder_name(std::time_t when);

// Creates <root>/<YYYYMMDDhhmm> (adding "-2", "-3"... if that minute is taken).
bool create_project_dir(std::time_t when, std::filesystem::path& out_dir, std::string* error = nullptr);

// "Nov 19, 2026  22:45" from a folder name; falls back to the folder name.
std::string project_display_name(const std::string& folder_name);

std::string frame_file_name(int index);           // frame_000001.jpg
int highest_frame_index(const std::filesystem::path& dir);
int count_frames(const std::filesystem::path& dir);

struct ProjectSummary {
    std::filesystem::path dir;
    std::string folder;
    std::string title;
    ProjectState state;
};

// All projects under projects_root(), newest first.
std::vector<ProjectSummary> list_projects();

// Finished exports in a project folder (lapse_*.gif / lapse_*.mp4), by name.
std::vector<std::string> list_exports(const std::filesystem::path& dir);

// Total size of all files in a project folder.
int64_t project_size_bytes(const std::filesystem::path& dir);

// Permanently deletes a project folder and everything in it. Refuses anything
// that is not a Lapsed project (no lapse.ini) directly inside projects_root().
bool delete_project_dir(const std::filesystem::path& dir, std::string* error = nullptr);

// "3d 4h", "12m 05s", ...
std::string format_duration(int64_t seconds);
// "12.3 GB", "640 MB"
std::string format_bytes(int64_t bytes);

}  // namespace model
