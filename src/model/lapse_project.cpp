#include "lapse_project.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>

namespace model {
namespace fs = std::filesystem;

namespace {

using KeyValues = std::map<std::string, std::string>;

std::string trim(const std::string& text) {
    const auto begin = text.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) {
        return {};
    }
    const auto end = text.find_last_not_of(" \t\r\n");
    return text.substr(begin, end - begin + 1);
}

bool read_key_values(const fs::path& file, KeyValues& values, std::string* error) {
    std::ifstream input(file);
    if (!input) {
        if (error) {
            *error = "cannot open " + file.string();
        }
        return false;
    }
    std::string line;
    while (std::getline(input, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';' || line[0] == '[') {
            continue;
        }
        const auto equals = line.find('=');
        if (equals == std::string::npos) {
            continue;
        }
        values[trim(line.substr(0, equals))] = trim(line.substr(equals + 1));
    }
    return true;
}

// Writes atomically (temp file + rename) so readers never see a partial file.
bool write_key_values(const fs::path& file, const KeyValues& values, std::string* error) {
    const fs::path temp = file.string() + ".tmp";
    {
        std::ofstream output(temp, std::ios::trunc);
        if (!output) {
            if (error) {
                *error = "cannot write " + temp.string();
            }
            return false;
        }
        for (const auto& [key, value] : values) {
            output << key << '=' << value << '\n';
        }
        output.flush();
        if (!output) {
            if (error) {
                *error = "write failed for " + temp.string();
            }
            return false;
        }
    }
    std::error_code ec;
    fs::rename(temp, file, ec);
    if (ec) {
        if (error) {
            *error = "rename failed for " + file.string() + ": " + ec.message();
        }
        return false;
    }
    return true;
}

int64_t to_int64(const KeyValues& values, const char* key, int64_t fallback = 0) {
    const auto it = values.find(key);
    if (it == values.end() || it->second.empty()) {
        return fallback;
    }
    char* end = nullptr;
    const long long parsed = std::strtoll(it->second.c_str(), &end, 10);
    return (end && *end == '\0') ? static_cast<int64_t>(parsed) : fallback;
}

std::string to_string_value(const KeyValues& values, const char* key) {
    const auto it = values.find(key);
    return it == values.end() ? std::string() : it->second;
}

// Values are single-line; keep messages from breaking the format.
std::string sanitize(std::string text) {
    std::replace(text.begin(), text.end(), '\n', ' ');
    std::replace(text.begin(), text.end(), '\r', ' ');
    return text;
}

bool parse_frame_index(const std::string& name, int& index) {
    // frame_NNNNNN.jpg
    if (name.size() < 11 || name.rfind("frame_", 0) != 0 ||
        name.compare(name.size() - 4, 4, ".jpg") != 0) {
        return false;
    }
    const std::string digits = name.substr(6, name.size() - 10);
    if (digits.empty() || !std::all_of(digits.begin(), digits.end(), ::isdigit)) {
        return false;
    }
    index = std::atoi(digits.c_str());
    return index > 0;
}

}  // namespace

const char* unit_label(IntervalUnit unit, bool plural) {
    switch (unit) {
        case IntervalUnit::Seconds: return plural ? "seconds" : "second";
        case IntervalUnit::Minutes: return plural ? "minutes" : "minute";
        case IntervalUnit::Hours:   return plural ? "hours" : "hour";
        case IntervalUnit::Days:    return plural ? "days" : "day";
    }
    return "";
}

const char* unit_code(IntervalUnit unit) {
    switch (unit) {
        case IntervalUnit::Seconds: return "s";
        case IntervalUnit::Minutes: return "m";
        case IntervalUnit::Hours:   return "h";
        case IntervalUnit::Days:    return "d";
    }
    return "s";
}

bool parse_unit_code(const std::string& code, IntervalUnit& unit) {
    if (code == "s") { unit = IntervalUnit::Seconds; return true; }
    if (code == "m") { unit = IntervalUnit::Minutes; return true; }
    if (code == "h") { unit = IntervalUnit::Hours; return true; }
    if (code == "d") { unit = IntervalUnit::Days; return true; }
    return false;
}

int64_t Interval::seconds() const {
    static constexpr int64_t kMultiplier[] = {1, 60, 3600, 86400};
    const int index = std::clamp(static_cast<int>(unit), 0, kIntervalUnitCount - 1);
    return static_cast<int64_t>(std::clamp(value, kIntervalMin, kIntervalMax)) * kMultiplier[index];
}

std::string Interval::describe() const {
    return std::to_string(value) + " " + unit_label(unit, value != 1);
}

const char* export_format_code(ExportFormat format) {
    return format == ExportFormat::Gif ? "gif" : "mp4";
}

const char* export_format_label(ExportFormat format) {
    return format == ExportFormat::Gif ? "GIF" : "MP4";
}

bool parse_export_format(const std::string& code, ExportFormat& format) {
    if (code == "gif") { format = ExportFormat::Gif; return true; }
    if (code == "mp4") { format = ExportFormat::Mp4; return true; }
    return false;
}

bool load_project_state(const fs::path& dir, ProjectState& state, std::string* error) {
    KeyValues values;
    if (!read_key_values(dir / kStateFile, values, error)) {
        return false;
    }
    ProjectState loaded;
    loaded.interval.value = static_cast<int>(
        std::clamp<int64_t>(to_int64(values, "interval_value", 10), kIntervalMin, kIntervalMax));
    IntervalUnit unit = IntervalUnit::Seconds;
    if (parse_unit_code(to_string_value(values, "interval_unit"), unit)) {
        loaded.interval.unit = unit;
    }
    loaded.status = to_string_value(values, "status") == "running" ? CaptureStatus::Running
                                                                   : CaptureStatus::Stopped;
    loaded.frames = static_cast<int>(to_int64(values, "frames"));
    loaded.last_frame = to_string_value(values, "last_frame");
    loaded.created = to_int64(values, "created");
    loaded.run_started = to_int64(values, "run_started");
    loaded.countdown_until = to_int64(values, "countdown_until");
    loaded.last_capture = to_int64(values, "last_capture");
    loaded.next_capture = to_int64(values, "next_capture");
    loaded.message = to_string_value(values, "message");
    state = loaded;
    return true;
}

bool save_project_state(const fs::path& dir, const ProjectState& state, std::string* error) {
    KeyValues values;
    values["version"] = "1";
    values["interval_value"] = std::to_string(state.interval.value);
    values["interval_unit"] = unit_code(state.interval.unit);
    values["status"] = state.status == CaptureStatus::Running ? "running" : "stopped";
    values["frames"] = std::to_string(state.frames);
    values["last_frame"] = sanitize(state.last_frame);
    values["created"] = std::to_string(state.created);
    values["run_started"] = std::to_string(state.run_started);
    values["countdown_until"] = std::to_string(state.countdown_until);
    values["last_capture"] = std::to_string(state.last_capture);
    values["next_capture"] = std::to_string(state.next_capture);
    values["message"] = sanitize(state.message);
    return write_key_values(dir / kStateFile, values, error);
}

bool load_export_state(const fs::path& dir, ExportState& state, std::string* error) {
    KeyValues values;
    if (!read_key_values(dir / kExportFile, values, error)) {
        return false;
    }
    ExportState loaded;
    const auto status = to_string_value(values, "status");
    if (status == "running") {
        loaded.status = ExportStatus::Running;
    } else if (status == "done") {
        loaded.status = ExportStatus::Done;
    } else if (status == "failed") {
        loaded.status = ExportStatus::Failed;
    }
    ExportFormat format = ExportFormat::Mp4;
    if (parse_export_format(to_string_value(values, "format"), format)) {
        loaded.format = format;
    }
    loaded.fps = static_cast<int>(to_int64(values, "fps", 24));
    loaded.progress = static_cast<int>(std::clamp<int64_t>(to_int64(values, "progress"), 0, 100));
    loaded.output = to_string_value(values, "output");
    loaded.message = to_string_value(values, "message");
    state = loaded;
    return true;
}

bool save_export_state(const fs::path& dir, const ExportState& state, std::string* error) {
    KeyValues values;
    switch (state.status) {
        case ExportStatus::None:    values["status"] = "none"; break;
        case ExportStatus::Running: values["status"] = "running"; break;
        case ExportStatus::Done:    values["status"] = "done"; break;
        case ExportStatus::Failed:  values["status"] = "failed"; break;
    }
    values["format"] = export_format_code(state.format);
    values["fps"] = std::to_string(state.fps);
    values["progress"] = std::to_string(state.progress);
    values["output"] = sanitize(state.output);
    values["message"] = sanitize(state.message);
    return write_key_values(dir / kExportFile, values, error);
}

fs::path projects_root() {
    if (const char* override_root = std::getenv("LAPSED_ROOT")) {
        if (override_root[0] != '\0') {
            return fs::path(override_root);
        }
    }
#if defined(LAPSED_DEFAULT_ROOT)
    return fs::path(LAPSED_DEFAULT_ROOT);
#else
    if (const char* home = std::getenv("HOME")) {
        if (home[0] != '\0') {
            return fs::path(home) / "Documents" / "lapsed";
        }
    }
    return fs::path("/tmp") / "lapsed";
#endif
}

std::string timestamp_folder_name(std::time_t when) {
    std::tm local{};
    localtime_r(&when, &local);
    char buffer[16] = {};
    std::strftime(buffer, sizeof(buffer), "%Y%m%d%H%M", &local);
    return buffer;
}

bool create_project_dir(std::time_t when, fs::path& out_dir, std::string* error) {
    const fs::path root = projects_root();
    std::error_code ec;
    fs::create_directories(root, ec);
    if (ec) {
        if (error) {
            *error = "cannot create " + root.string() + ": " + ec.message();
        }
        return false;
    }
    const std::string base = timestamp_folder_name(when);
    for (int attempt = 1; attempt < 100; ++attempt) {
        const fs::path candidate = root / (attempt == 1 ? base : base + "-" + std::to_string(attempt));
        if (fs::create_directory(candidate, ec)) {
            out_dir = candidate;
            return true;
        }
        if (ec) {
            if (error) {
                *error = "cannot create " + candidate.string() + ": " + ec.message();
            }
            return false;
        }
    }
    if (error) {
        *error = "too many projects started in the same minute";
    }
    return false;
}

std::string project_display_name(const std::string& folder_name) {
    if (folder_name.size() < 12 ||
        !std::all_of(folder_name.begin(), folder_name.begin() + 12, ::isdigit)) {
        return folder_name;
    }
    static constexpr const char* kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                              "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    const int month = std::atoi(folder_name.substr(4, 2).c_str());
    if (month < 1 || month > 12) {
        return folder_name;
    }
    std::string text = kMonths[month - 1];
    text += " " + std::to_string(std::atoi(folder_name.substr(6, 2).c_str()));
    text += ", " + folder_name.substr(0, 4);
    text += "  " + folder_name.substr(8, 2) + ":" + folder_name.substr(10, 2);
    if (folder_name.size() > 12) {
        text += " (" + folder_name.substr(13) + ")";
    }
    return text;
}

std::string frame_file_name(int index) {
    char buffer[32] = {};
    std::snprintf(buffer, sizeof(buffer), "frame_%06d.jpg", index);
    return buffer;
}

int highest_frame_index(const fs::path& dir) {
    int highest = 0;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        int index = 0;
        if (parse_frame_index(entry.path().filename().string(), index)) {
            highest = std::max(highest, index);
        }
    }
    return highest;
}

int count_frames(const fs::path& dir) {
    int count = 0;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        int index = 0;
        if (parse_frame_index(entry.path().filename().string(), index)) {
            ++count;
        }
    }
    return count;
}

std::vector<ProjectSummary> list_projects() {
    std::vector<ProjectSummary> projects;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(projects_root(), ec)) {
        if (!entry.is_directory(ec)) {
            continue;
        }
        ProjectSummary summary;
        summary.dir = entry.path();
        summary.folder = entry.path().filename().string();
        if (!load_project_state(summary.dir, summary.state)) {
            continue;  // not a Lapsed project
        }
        summary.title = project_display_name(summary.folder);
        projects.push_back(std::move(summary));
    }
    std::sort(projects.begin(), projects.end(), [](const auto& a, const auto& b) {
        return a.folder > b.folder;  // YYYYMMDDhhmm sorts chronologically
    });
    return projects;
}

std::vector<std::string> list_exports(const fs::path& dir) {
    std::vector<std::string> exports;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        const std::string name = entry.path().filename().string();
        const std::string ext = entry.path().extension().string();
        if (name.rfind("lapse_", 0) == 0 && (ext == ".gif" || ext == ".mp4") && entry.is_regular_file(ec)) {
            exports.push_back(name);
        }
    }
    std::sort(exports.begin(), exports.end());
    return exports;
}

int64_t project_size_bytes(const fs::path& dir) {
    int64_t total = 0;
    std::error_code ec;
    for (const auto& entry : fs::recursive_directory_iterator(dir, ec)) {
        if (entry.is_regular_file(ec)) {
            total += static_cast<int64_t>(entry.file_size(ec));
        }
    }
    return total;
}

bool delete_project_dir(const fs::path& dir, std::string* error) {
    std::error_code ec;
    const fs::path root = fs::weakly_canonical(projects_root(), ec);
    const fs::path target = fs::weakly_canonical(dir, ec);
    if (ec || target.parent_path() != root || target.filename().empty() ||
        !fs::is_regular_file(target / kStateFile, ec)) {
        if (error) *error = "not a Lapsed project folder";
        return false;
    }
    fs::remove_all(target, ec);
    if (ec) {
        if (error) *error = ec.message();
        return false;
    }
    return true;
}

std::string format_duration(int64_t seconds) {
    if (seconds < 0) {
        seconds = 0;
    }
    const int64_t days = seconds / 86400;
    const int64_t hours = (seconds % 86400) / 3600;
    const int64_t minutes = (seconds % 3600) / 60;
    const int64_t secs = seconds % 60;
    char buffer[32] = {};
    if (days > 0) {
        std::snprintf(buffer, sizeof(buffer), "%lldd %lldh", static_cast<long long>(days),
                      static_cast<long long>(hours));
    } else if (hours > 0) {
        std::snprintf(buffer, sizeof(buffer), "%lldh %02lldm", static_cast<long long>(hours),
                      static_cast<long long>(minutes));
    } else if (minutes > 0) {
        std::snprintf(buffer, sizeof(buffer), "%lldm %02llds", static_cast<long long>(minutes),
                      static_cast<long long>(secs));
    } else {
        std::snprintf(buffer, sizeof(buffer), "%llds", static_cast<long long>(secs));
    }
    return buffer;
}

std::string format_bytes(int64_t bytes) {
    char buffer[32] = {};
    const double gb = static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0);
    if (gb >= 1.0) {
        std::snprintf(buffer, sizeof(buffer), "%.1f GB", gb);
    } else if (bytes >= 1024 * 1024) {
        std::snprintf(buffer, sizeof(buffer), "%.0f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    } else {
        std::snprintf(buffer, sizeof(buffer), "%.0f KB", static_cast<double>(bytes) / 1024.0);
    }
    return buffer;
}

}  // namespace model
