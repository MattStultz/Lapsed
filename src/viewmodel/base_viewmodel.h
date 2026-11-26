/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 *
 * Lapsed view model: owns navigation and all UI-facing state, and turns user
 * actions into calls on the capture/export services. Screens observe
 * `revision_subject()` and re-read whatever state they display.
 */

#pragma once

#include "subjects.h"
#include "base_model.h"
#include "lapse_project.h"

#include "lvgl.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace viewmodel {

enum class NoticeTone {
    Default = 0,
    Success = 1,
    Warning = 2,
    Error   = 3,
};

inline constexpr std::array<int, 7> kExportFrameRates = {5, 10, 12, 15, 24, 30, 60};

class BaseViewModel {
public:
    BaseViewModel();
    ~BaseViewModel();

    BaseViewModel(const BaseViewModel&) = delete;
    BaseViewModel& operator=(const BaseViewModel&) = delete;

    // --- Subjects -----------------------------------------------------------
    lv_subject_t* title_subject();
    lv_subject_t* dark_mode_subject();
    lv_subject_t* current_page_subject();
    lv_subject_t* quit_requested_subject();
    lv_subject_t* revision_subject();  // bumped whenever displayed state changes
    lv_subject_t* notice_subject();    // bumped when a new notice should be toasted

    bool is_dark_mode() const;
    void set_dark_mode(bool enabled);
    void toggle_dark_mode();

    model::AppPage current_page() const;

    // --- Startup / polling ----------------------------------------------------
    // Opens the project that is currently capturing, if any, else Home.
    void start();
    // Re-reads project / export state from disk (called every second).
    void refresh();

    // --- Home -----------------------------------------------------------------
    int home_index() const;
    int project_count() const;
    void home_move(int delta);
    void home_activate();
    void open_new_lapse();
    void open_project_list();

    // --- Project list -----------------------------------------------------------
    const std::vector<model::ProjectSummary>& projects() const;
    int project_index() const;
    bool project_capturing(size_t index) const;
    void project_move(int delta);
    void open_selected_project();
    // Delete flow: request_delete_selected() checks the project can be deleted
    // (not recording/exporting) and tells the UI to show the confirm screen.
    bool request_delete_selected();
    void delete_selected_project();

    // --- Interval editor --------------------------------------------------------
    const model::Interval& draft_interval() const;
    int interval_focus() const;  // 0 = number, 1 = unit
    void interval_step(int delta);
    void interval_focus_move(int delta);
    void start_new_lapse();

    // --- Project --------------------------------------------------------------
    const std::filesystem::path& project_dir() const;
    const model::ProjectState& project_state() const;
    const model::ExportState& export_state() const;
    bool capturing() const;
    bool exporting() const;
    int64_t free_bytes() const;
    bool can_start() const;
    bool can_stop() const;
    bool can_export() const;
    void start_capture();
    void stop_capture();
    void open_export();

    // --- Export ---------------------------------------------------------------
    int export_fps() const;
    void export_fps_step(int delta);
    void start_export(model::ExportFormat format);

    // --- Player -----------------------------------------------------------------
    const std::vector<std::string>& exports() const;
    bool can_view() const;
    void open_player();
    int player_index() const;
    void player_step(int delta);
    std::filesystem::path player_file() const;

    // --- Navigation / lifecycle -------------------------------------------------
    void go_back();
    bool exit_needs_confirmation() const;
    void request_quit();
    void stop_capture_and_quit();

    bool screen_on() const;
    void set_screen_on(bool on);

    const std::string& notice_text() const;
    NoticeTone notice_tone() const;

private:
    void show_page(model::AppPage page);
    void open_project(const std::filesystem::path& dir);
    void load_project_list();
    void reload_project(bool announce_changes);
    void notify(const std::string& text, NoticeTone tone);
    void publish();

    model::BaseModel model_;

    int home_index_{0};
    std::vector<model::ProjectSummary> projects_;
    std::vector<bool> projects_capturing_;
    int project_index_{0};

    model::Interval draft_interval_{};
    int interval_focus_{0};

    std::filesystem::path project_dir_;
    model::ProjectState project_state_{};
    model::ExportState export_state_{};
    bool capturing_{false};
    bool exporting_{false};
    int64_t free_bytes_{-1};
    int64_t export_requested_at_{0};
    std::vector<std::string> exports_;
    int player_index_{0};

    size_t export_fps_index_{4};  // 24 fps
    bool screen_on_{true};

    std::string notice_text_;
    NoticeTone notice_tone_{NoticeTone::Default};

    reactive::StringSubject<48> title_subject_;
    reactive::BoolSubject dark_mode_subject_;
    reactive::IntSubject current_page_subject_;
    reactive::BoolSubject quit_requested_subject_;
    reactive::IntSubject revision_subject_;
    reactive::IntSubject notice_subject_;
};

} // namespace viewmodel
