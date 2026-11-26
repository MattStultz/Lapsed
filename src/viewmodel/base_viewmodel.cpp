/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "base_viewmodel.h"

#include "capture_service.h"
#include "export_service.h"
#include "storage.h"

#include <algorithm>
#include <ctime>

namespace viewmodel {
namespace fs = std::filesystem;

namespace {

int page_to_int(model::AppPage page) {
    return static_cast<int>(page);
}

}  // namespace

BaseViewModel::BaseViewModel()
    : title_subject_(model_.app_title()),
      dark_mode_subject_(model_.dark_mode()),
      current_page_subject_(page_to_int(model_.current_page())),
      quit_requested_subject_(false),
      revision_subject_(0),
      notice_subject_(0) {}

BaseViewModel::~BaseViewModel() = default;

lv_subject_t* BaseViewModel::title_subject() { return title_subject_.native(); }
lv_subject_t* BaseViewModel::dark_mode_subject() { return dark_mode_subject_.native(); }
lv_subject_t* BaseViewModel::current_page_subject() { return current_page_subject_.native(); }
lv_subject_t* BaseViewModel::quit_requested_subject() { return quit_requested_subject_.native(); }
lv_subject_t* BaseViewModel::revision_subject() { return revision_subject_.native(); }
lv_subject_t* BaseViewModel::notice_subject() { return notice_subject_.native(); }

bool BaseViewModel::is_dark_mode() const { return model_.dark_mode(); }

void BaseViewModel::set_dark_mode(bool enabled) {
    model_.set_dark_mode(enabled);
    dark_mode_subject_.set(enabled);
    publish();
}

void BaseViewModel::toggle_dark_mode() {
    set_dark_mode(!model_.dark_mode());
}

model::AppPage BaseViewModel::current_page() const { return model_.current_page(); }

// ---------------------------------------------------------------------------
// Startup / polling
// ---------------------------------------------------------------------------

void BaseViewModel::start() {
    const fs::path running = platform::capture::find_running_project(model::projects_root());
    if (!running.empty()) {
        open_project(running);
        return;
    }
    load_project_list();
    show_page(model::AppPage::Home);
}

void BaseViewModel::refresh() {
    switch (current_page()) {
        case model::AppPage::Project:
        case model::AppPage::Export:
        case model::AppPage::Player:
            reload_project(true);
            break;
        case model::AppPage::Projects:
            // Keep the "recording" dots honest without rebuilding the list.
            for (size_t i = 0; i < projects_.size(); ++i) {
                const bool running = platform::capture::is_running(projects_[i].dir);
                if (running != projects_capturing_[i]) {
                    projects_capturing_[i] = running;
                    publish();
                }
            }
            break;
        default:
            break;
    }
}

// ---------------------------------------------------------------------------
// Home
// ---------------------------------------------------------------------------

int BaseViewModel::home_index() const { return home_index_; }

int BaseViewModel::project_count() const { return static_cast<int>(projects_.size()); }

void BaseViewModel::home_move(int delta) {
    home_index_ = std::clamp(home_index_ + delta, 0, 1);
    publish();
}

void BaseViewModel::home_activate() {
    if (home_index_ == 0) {
        open_new_lapse();
    } else {
        open_project_list();
    }
}

void BaseViewModel::open_new_lapse() {
    home_index_ = 0;
    interval_focus_ = 0;
    show_page(model::AppPage::Interval);
}

void BaseViewModel::open_project_list() {
    home_index_ = 1;
    load_project_list();
    project_index_ = std::clamp(project_index_, 0, std::max(0, project_count() - 1));
    show_page(model::AppPage::Projects);
}

// ---------------------------------------------------------------------------
// Project list
// ---------------------------------------------------------------------------

const std::vector<model::ProjectSummary>& BaseViewModel::projects() const { return projects_; }

int BaseViewModel::project_index() const { return project_index_; }

bool BaseViewModel::project_capturing(size_t index) const {
    return index < projects_capturing_.size() && projects_capturing_[index];
}

void BaseViewModel::project_move(int delta) {
    if (projects_.empty()) {
        return;
    }
    project_index_ = std::clamp(project_index_ + delta, 0, project_count() - 1);
    publish();
}

void BaseViewModel::open_selected_project() {
    if (projects_.empty()) {
        open_new_lapse();
        return;
    }
    open_project(projects_[static_cast<size_t>(project_index_)].dir);
}

bool BaseViewModel::request_delete_selected() {
    if (projects_.empty()) {
        return false;
    }
    const auto& project = projects_[static_cast<size_t>(project_index_)];
    if (platform::capture::is_running(project.dir)) {
        notify("Stop this time lapse before deleting it", NoticeTone::Warning);
        return false;
    }
    if (platform::exporter::is_running(project.dir)) {
        notify("Wait for the export to finish first", NoticeTone::Warning);
        return false;
    }
    return true;
}

void BaseViewModel::delete_selected_project() {
    if (!request_delete_selected()) {
        return;
    }
    const auto project = projects_[static_cast<size_t>(project_index_)];
    std::string error;
    if (!model::delete_project_dir(project.dir, &error)) {
        notify("Could not delete: " + error, NoticeTone::Error);
        return;
    }
    if (project_dir_ == project.dir) {
        project_dir_.clear();
    }
    load_project_list();
    notify("Deleted " + project.title, NoticeTone::Default);
    publish();
}

// ---------------------------------------------------------------------------
// Interval editor
// ---------------------------------------------------------------------------

const model::Interval& BaseViewModel::draft_interval() const { return draft_interval_; }

int BaseViewModel::interval_focus() const { return interval_focus_; }

void BaseViewModel::interval_step(int delta) {
    if (interval_focus_ == 0) {
        draft_interval_.value =
            std::clamp(draft_interval_.value + delta, model::kIntervalMin, model::kIntervalMax);
    } else {
        const int unit = (static_cast<int>(draft_interval_.unit) + (delta > 0 ? 1 : -1) +
                          model::kIntervalUnitCount) % model::kIntervalUnitCount;
        draft_interval_.unit = static_cast<model::IntervalUnit>(unit);
    }
    publish();
}

void BaseViewModel::interval_focus_move(int delta) {
    interval_focus_ = std::clamp(interval_focus_ + delta, 0, 1);
    publish();
}

void BaseViewModel::start_new_lapse() {
    const fs::path running = platform::capture::find_running_project(model::projects_root());
    if (!running.empty()) {
        notify("Another time lapse is already running", NoticeTone::Warning);
        open_project(running);
        return;
    }

    fs::path dir;
    std::string error;
    const std::time_t now = std::time(nullptr);
    if (!model::create_project_dir(now, dir, &error)) {
        notify("Could not create project: " + error, NoticeTone::Error);
        return;
    }
    model::ProjectState state;
    state.interval = draft_interval_;
    state.created = static_cast<int64_t>(now);
    if (!model::save_project_state(dir, state, &error)) {
        notify("Could not save project: " + error, NoticeTone::Error);
        return;
    }
    open_project(dir);
    start_capture();
}

// ---------------------------------------------------------------------------
// Project
// ---------------------------------------------------------------------------

const fs::path& BaseViewModel::project_dir() const { return project_dir_; }
const model::ProjectState& BaseViewModel::project_state() const { return project_state_; }
const model::ExportState& BaseViewModel::export_state() const { return export_state_; }
bool BaseViewModel::capturing() const { return capturing_; }
bool BaseViewModel::exporting() const { return exporting_; }
int64_t BaseViewModel::free_bytes() const { return free_bytes_; }

bool BaseViewModel::can_start() const { return !capturing_ && !exporting_; }

bool BaseViewModel::can_stop() const { return capturing_; }

bool BaseViewModel::can_export() const {
    return !capturing_ && !exporting_ && project_state_.frames > 0;
}

void BaseViewModel::start_capture() {
    if (!can_start() || project_dir_.empty()) {
        return;
    }
    const fs::path running = platform::capture::find_running_project(model::projects_root());
    if (!running.empty() && running != project_dir_) {
        notify("Another time lapse is already running", NoticeTone::Warning);
        return;
    }
    const int64_t free = platform::storage::free_bytes(project_dir_);
    const int64_t minimum = platform::storage::minimum_free_bytes();
    if (free >= 0 && free < minimum) {
        notify("Not enough space: less than " + model::format_bytes(minimum) + " free",
               NoticeTone::Error);
        return;
    }
    std::string error;
    // No "started" toast: the on-screen countdown already says so and a toast
    // would cover it.
    if (!platform::capture::start(project_dir_, &error)) {
        notify("Could not start: " + error, NoticeTone::Error);
    }
    reload_project(false);
}

void BaseViewModel::stop_capture() {
    if (!capturing_) {
        return;
    }
    platform::capture::stop(project_dir_);
    reload_project(false);
    notify("Time lapse stopped", NoticeTone::Default);
}

void BaseViewModel::open_export() {
    if (!can_export()) {
        return;
    }
    show_page(model::AppPage::Export);
}

// ---------------------------------------------------------------------------
// Export
// ---------------------------------------------------------------------------

int BaseViewModel::export_fps() const { return kExportFrameRates[export_fps_index_]; }

void BaseViewModel::export_fps_step(int delta) {
    const int next = static_cast<int>(export_fps_index_) + delta;
    export_fps_index_ = static_cast<size_t>(
        std::clamp(next, 0, static_cast<int>(kExportFrameRates.size()) - 1));
    publish();
}

void BaseViewModel::start_export(model::ExportFormat format) {
    if (!can_export()) {
        return;
    }
    std::string error;
    if (!platform::exporter::start(project_dir_, format, export_fps(), &error)) {
        notify("Export failed: " + error, NoticeTone::Error);
        return;
    }
    export_requested_at_ = static_cast<int64_t>(std::time(nullptr));
    notify(std::string("Exporting ") + model::export_format_label(format) + "...", NoticeTone::Default);
    reload_project(false);
    show_page(model::AppPage::Project);
}

// ---------------------------------------------------------------------------
// Player
// ---------------------------------------------------------------------------

const std::vector<std::string>& BaseViewModel::exports() const { return exports_; }

bool BaseViewModel::can_view() const { return !exports_.empty() && !exporting_; }

void BaseViewModel::open_player() {
    if (!can_view()) {
        return;
    }
    // Start with the newest export (exports_ is sorted by name, so pick by time).
    player_index_ = 0;
    std::error_code ec;
    fs::file_time_type newest{};
    for (size_t i = 0; i < exports_.size(); ++i) {
        const auto stamp = fs::last_write_time(project_dir_ / exports_[i], ec);
        if (!ec && (i == 0 || stamp > newest)) {
            newest = stamp;
            player_index_ = static_cast<int>(i);
        }
    }
    show_page(model::AppPage::Player);
}

int BaseViewModel::player_index() const { return player_index_; }

void BaseViewModel::player_step(int delta) {
    if (exports_.empty()) {
        return;
    }
    const int count = static_cast<int>(exports_.size());
    player_index_ = ((player_index_ + delta) % count + count) % count;
    publish();
}

fs::path BaseViewModel::player_file() const {
    if (exports_.empty()) {
        return {};
    }
    return project_dir_ / exports_[static_cast<size_t>(std::clamp(player_index_, 0, static_cast<int>(exports_.size()) - 1))];
}

// ---------------------------------------------------------------------------
// Navigation / lifecycle
// ---------------------------------------------------------------------------

void BaseViewModel::go_back() {
    switch (current_page()) {
        case model::AppPage::Projects:
        case model::AppPage::Interval:
            load_project_list();
            show_page(model::AppPage::Home);
            break;
        case model::AppPage::Project:
            open_project_list();
            break;
        case model::AppPage::Export:
        case model::AppPage::Player:
            show_page(model::AppPage::Project);
            break;
        case model::AppPage::Home:
            request_quit();
            break;
    }
}

bool BaseViewModel::exit_needs_confirmation() const {
    return !platform::capture::find_running_project(model::projects_root()).empty();
}

void BaseViewModel::request_quit() {
    quit_requested_subject_.set(true);
}

void BaseViewModel::stop_capture_and_quit() {
    const fs::path running = platform::capture::find_running_project(model::projects_root());
    if (!running.empty()) {
        platform::capture::stop(running);
    }
    request_quit();
}

bool BaseViewModel::screen_on() const { return screen_on_; }

void BaseViewModel::set_screen_on(bool on) {
    if (screen_on_ == on) {
        return;
    }
    screen_on_ = on;
    if (on) {
        refresh();
    }
    publish();
}

const std::string& BaseViewModel::notice_text() const { return notice_text_; }

NoticeTone BaseViewModel::notice_tone() const { return notice_tone_; }

// ---------------------------------------------------------------------------
// Internals
// ---------------------------------------------------------------------------

void BaseViewModel::show_page(model::AppPage page) {
    model_.set_current_page(page);
    switch (page) {
        case model::AppPage::Home:
            title_subject_.set(model_.app_title());
            break;
        case model::AppPage::Projects:
            title_subject_.set("Projects");
            break;
        case model::AppPage::Interval:
            title_subject_.set("New time lapse");
            break;
        case model::AppPage::Project:
            title_subject_.set(model::project_display_name(project_dir_.filename().string()).c_str());
            break;
        case model::AppPage::Export:
            title_subject_.set("Export");
            break;
        case model::AppPage::Player:
            title_subject_.set("Playback");
            break;
    }
    current_page_subject_.set(page_to_int(page));
    publish();
}

void BaseViewModel::open_project(const fs::path& dir) {
    project_dir_ = dir;
    project_state_ = {};
    export_state_ = {};
    exports_.clear();
    capturing_ = false;
    exporting_ = false;
    reload_project(false);
    show_page(model::AppPage::Project);
}

void BaseViewModel::load_project_list() {
    projects_ = model::list_projects();
    projects_capturing_.assign(projects_.size(), false);
    for (size_t i = 0; i < projects_.size(); ++i) {
        projects_capturing_[i] = platform::capture::is_running(projects_[i].dir);
    }
    project_index_ = std::clamp(project_index_, 0, std::max(0, project_count() - 1));
}

void BaseViewModel::reload_project(bool announce_changes) {
    if (project_dir_.empty()) {
        return;
    }
    const bool was_capturing = capturing_;
    const bool was_exporting = exporting_;
    const model::ProjectState previous_state = project_state_;
    const model::ExportState previous_export = export_state_;

    model::ProjectState state;
    if (model::load_project_state(project_dir_, state)) {
        project_state_ = state;
    }
    model::ExportState export_state;
    export_state_ = model::load_export_state(project_dir_, export_state) ? export_state : model::ExportState{};

    capturing_ = platform::capture::is_running(project_dir_);
    // The worker takes export.lock within milliseconds of starting; allow a
    // short grace period so the UI does not flicker before that happens.
    const bool export_just_requested =
        export_state_.status == model::ExportStatus::Running &&
        std::time(nullptr) - export_requested_at_ < 3;
    exporting_ = platform::exporter::is_running(project_dir_) || export_just_requested;
    free_bytes_ = platform::storage::free_bytes(project_dir_);
    const auto previous_exports = exports_;
    exports_ = model::list_exports(project_dir_);

    if (announce_changes) {
        if (was_capturing && !capturing_ && !project_state_.message.empty()) {
            notify(project_state_.message, NoticeTone::Warning);
        }
        if (was_exporting && !exporting_) {
            if (export_state_.status == model::ExportStatus::Done) {
                notify("Saved " + export_state_.output, NoticeTone::Success);
            } else if (export_state_.status == model::ExportStatus::Failed) {
                notify("Export failed: " + export_state_.message, NoticeTone::Error);
            } else {
                notify("Export was interrupted", NoticeTone::Warning);
            }
        }
    }

    const bool changed = was_capturing != capturing_ || was_exporting != exporting_ ||
                         previous_state.frames != project_state_.frames ||
                         previous_state.last_frame != project_state_.last_frame ||
                         previous_state.message != project_state_.message ||
                         previous_export.progress != export_state_.progress ||
                         previous_export.status != export_state_.status ||
                         previous_exports != exports_ || capturing_;
    if (changed) {
        publish();  // capturing: countdown ticks every second
    }
}

void BaseViewModel::notify(const std::string& text, NoticeTone tone) {
    notice_text_ = text;
    notice_tone_ = tone;
    notice_subject_.set(notice_subject_.value() + 1);
}

void BaseViewModel::publish() {
    revision_subject_.set(revision_subject_.value() + 1);
}

} // namespace viewmodel
