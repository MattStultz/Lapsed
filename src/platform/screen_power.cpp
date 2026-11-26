#include "screen_power.h"

#if !USE_DESKTOP
#include "process_util.h"

#include <cstdio>
#include <filesystem>
#include <string>
#endif

namespace platform::screen_power {

#if USE_DESKTOP

void set_display_on(bool) {}
void restore() {}

#else

namespace {

namespace fs = std::filesystem;

bool g_display_off = false;
int g_saved_brightness = -1;

fs::path backlight_dir() {
    const fs::path preferred = "/sys/class/backlight/backlight";
    std::error_code ec;
    if (fs::exists(preferred / "brightness", ec)) {
        return preferred;
    }
    for (const auto& entry : fs::directory_iterator("/sys/class/backlight", ec)) {
        if (fs::exists(entry.path() / "brightness", ec)) {
            return entry.path();
        }
    }
    return {};
}

int read_int(const fs::path& file) {
    FILE* input = std::fopen(file.c_str(), "r");
    if (!input) {
        return -1;
    }
    int value = -1;
    if (std::fscanf(input, "%d", &value) != 1) {
        value = -1;
    }
    std::fclose(input);
    return value;
}

bool write_int(const fs::path& file, int value) {
    if (FILE* output = std::fopen(file.c_str(), "w")) {
        const bool ok = std::fprintf(output, "%d\n", value) > 0;
        return (std::fclose(output) == 0) && ok;
    }
    // The sysfs node is usually root-only; Raspberry Pi OS grants the default
    // user passwordless sudo, so try that without prompting (-n).
    std::string sudo;
    if (!platform::proc::find_program("sudo", sudo)) {
        return false;
    }
    const std::string command = "echo " + std::to_string(value) + " > " + file.string();
    return platform::proc::run_command({sudo, "-n", "/bin/sh", "-c", command}, 3000) == 0;
}

}  // namespace

void set_display_on(bool on) {
    const fs::path dir = backlight_dir();
    if (dir.empty()) {
        return;
    }
    const fs::path brightness = dir / "brightness";
    if (!on) {
        if (g_display_off) {
            return;
        }
        const int current = read_int(brightness);
        if (current > 0) {
            g_saved_brightness = current;
        } else if (g_saved_brightness <= 0) {
            g_saved_brightness = read_int(dir / "max_brightness");
        }
        g_display_off = write_int(brightness, 0);
        return;
    }
    if (!g_display_off) {
        return;
    }
    int value = g_saved_brightness;
    if (value <= 0) {
        value = read_int(dir / "max_brightness");
    }
    if (value > 0 && write_int(brightness, value)) {
        g_display_off = false;
    }
}

void restore() {
    set_display_on(true);
}

#endif

}  // namespace platform::screen_power
