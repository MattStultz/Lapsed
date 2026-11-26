#include "projects_screen.h"

#include "keys.h"
#include "ui_kit.h"

#include <filesystem>
#include <string>

namespace screen {

ProjectsScreen::ProjectsScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
}

ProjectsScreen::~ProjectsScreen() {
    if (confirm_ && lv_obj_is_valid(confirm_)) {
        lv_obj_delete(confirm_);
    }
}

void ProjectsScreen::build_content(lv_obj_t* content) {
    list_ = lv_obj_create(content);
    lv_obj_remove_style_all(list_);
    lv_obj_set_size(list_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_flow(list_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(list_, 6, 0);
    lv_obj_set_style_pad_row(list_, 4, 0);
    lv_obj_set_scrollbar_mode(list_, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_add_flag(list_, LV_OBJ_FLAG_SCROLLABLE);

    empty_ = view::ui::label(content, view::ui::font(assets(), 14), "No projects yet.\nPress 4 to start one.");
    lv_obj_set_style_text_align(empty_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(empty_);

    rebuild_rows();
    build_confirm();
}

void ProjectsScreen::build_confirm() {
    confirm_ = view::ui::box(lv_layer_top(), LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(confirm_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(confirm_, LV_OPA_60, 0);

    confirm_panel_ = view::ui::box(confirm_, 292, 132);
    lv_obj_center(confirm_panel_);
    lv_obj_set_style_radius(confirm_panel_, 8, 0);
    lv_obj_set_style_bg_opa(confirm_panel_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(confirm_panel_, 1, 0);

    confirm_title_ = view::ui::label(confirm_panel_, view::ui::font(assets(), 16, true),
                                     LV_SYMBOL_TRASH "  Delete project?");
    lv_obj_align(confirm_title_, LV_ALIGN_TOP_LEFT, 14, 10);
    confirm_name_ = view::ui::label(confirm_panel_, view::ui::font(assets(), 14, true));
    lv_obj_align(confirm_name_, LV_ALIGN_TOP_LEFT, 14, 36);
    confirm_detail_ = view::ui::label(confirm_panel_, view::ui::font(assets(), 12));
    lv_obj_align(confirm_detail_, LV_ALIGN_TOP_LEFT, 14, 56);
    confirm_warning_ = view::ui::label(confirm_panel_, view::ui::font(assets(), 10),
                                       "All photos and exports in this folder will be\npermanently deleted. This can't be undone.");
    lv_obj_align(confirm_warning_, LV_ALIGN_TOP_LEFT, 14, 74);

    // Deleting needs a different key than the one that opened this screen,
    // so a double press of 8 can't delete by accident.
    confirm_cancel_ = view::ui::label(confirm_panel_, view::ui::font(assets(), 12, true), "[ESC] Cancel");
    lv_obj_align(confirm_cancel_, LV_ALIGN_BOTTOM_LEFT, 14, -8);
    confirm_delete_ = view::ui::label(confirm_panel_, view::ui::font(assets(), 12, true), "[ENTER] Delete");
    lv_obj_align(confirm_delete_, LV_ALIGN_BOTTOM_RIGHT, -14, -8);

    lv_obj_add_flag(confirm_, LV_OBJ_FLAG_HIDDEN);
}

void ProjectsScreen::show_confirm() {
    const auto& projects = view_model().projects();
    const int index = view_model().project_index();
    if (index < 0 || index >= static_cast<int>(projects.size())) {
        return;
    }
    const auto& project = projects[static_cast<size_t>(index)];

    int exports = 0;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(project.dir, ec)) {
        if (entry.path().filename().string().rfind("lapse_", 0) == 0) {
            ++exports;
        }
    }
    std::string detail = std::to_string(project.state.frames) +
                         (project.state.frames == 1 ? " photo" : " photos");
    if (exports > 0) {
        detail += ", " + std::to_string(exports) + (exports == 1 ? " export" : " exports");
    }
    detail += "  -  " + model::format_bytes(model::project_size_bytes(project.dir));
    lv_label_set_text(confirm_name_, project.title.c_str());
    lv_label_set_text(confirm_detail_, detail.c_str());

    const auto colors = view::palette(view_model().is_dark_mode());
    lv_obj_set_style_bg_color(confirm_panel_, colors.surface, 0);
    lv_obj_set_style_border_color(confirm_panel_, colors.error, 0);
    lv_obj_set_style_text_color(confirm_title_, colors.error, 0);
    lv_obj_set_style_text_color(confirm_name_, colors.text, 0);
    lv_obj_set_style_text_color(confirm_detail_, colors.text, 0);
    lv_obj_set_style_text_color(confirm_warning_, colors.text_disabled, 0);
    lv_obj_set_style_text_color(confirm_cancel_, colors.text, 0);
    lv_obj_set_style_text_color(confirm_delete_, colors.error, 0);

    lv_obj_move_foreground(confirm_);
    lv_obj_remove_flag(confirm_, LV_OBJ_FLAG_HIDDEN);
}

void ProjectsScreen::hide_confirm() {
    lv_obj_add_flag(confirm_, LV_OBJ_FLAG_HIDDEN);
}

bool ProjectsScreen::confirm_visible() const {
    return confirm_ && !lv_obj_has_flag(confirm_, LV_OBJ_FLAG_HIDDEN);
}

bool ProjectsScreen::handle_back() {
    if (confirm_visible()) {
        hide_confirm();
        return true;
    }
    return false;
}

void ProjectsScreen::rebuild_rows() {
    lv_obj_clean(list_);
    rows_.clear();
    const auto& projects = view_model().projects();
    for (size_t i = 0; i < projects.size(); ++i) {
        Row row;
        row.box = view::ui::box(list_, LV_PCT(100), 42);
        lv_obj_set_style_pad_hor(row.box, 8, 0);
        row.title = view::ui::label(row.box, view::ui::font(assets(), 14, true), projects[i].title.c_str());
        lv_obj_align(row.title, LV_ALIGN_TOP_LEFT, 0, 4);
        row.detail = view::ui::label(row.box, view::ui::font(assets(), 12));
        lv_obj_align(row.detail, LV_ALIGN_BOTTOM_LEFT, 0, -4);
        row.badge = view::ui::label(row.box, view::ui::font(assets(), 12, true));
        lv_obj_align(row.badge, LV_ALIGN_RIGHT_MID, 0, 0);
        rows_.push_back(row);
    }
    scrolled_to_ = -1;

    if (projects.empty()) {
        lv_obj_add_flag(list_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(empty_, LV_OBJ_FLAG_HIDDEN);
        soft_keys().set_key(0, LV_SYMBOL_PLUS, "New", view::widgets::SoftKeyTone::Primary);
    } else {
        lv_obj_remove_flag(list_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(empty_, LV_OBJ_FLAG_HIDDEN);
        soft_keys().set_key(0, LV_SYMBOL_RIGHT, "Open", view::widgets::SoftKeyTone::Primary);
    }
    if (projects.empty()) {
        soft_keys().clear_key(4);
    } else {
        soft_keys().set_key(4, LV_SYMBOL_TRASH, "Delete", view::widgets::SoftKeyTone::Danger);
    }
}

void ProjectsScreen::refresh() {
    const auto& projects = view_model().projects();
    if (projects.size() != rows_.size()) {
        rebuild_rows();
    }
    const auto colors = view::palette(view_model().is_dark_mode());
    lv_obj_set_style_text_color(empty_, colors.text_disabled, 0);

    const int selected = view_model().project_index();
    for (size_t i = 0; i < rows_.size(); ++i) {
        const auto& project = projects[i];
        auto& row = rows_[i];
        const bool is_selected = static_cast<int>(i) == selected;
        view::ui::set_selected(row.box, is_selected, colors);

        std::string detail = std::to_string(project.state.frames) +
                             (project.state.frames == 1 ? " photo" : " photos") +
                             "  -  every " + project.state.interval.describe();
        lv_label_set_text(row.detail, detail.c_str());

        const bool capturing = view_model().project_capturing(i);
        lv_label_set_text(row.badge, capturing ? LV_SYMBOL_VIDEO " REC" : "");
        lv_obj_set_style_text_color(row.title, colors.text, 0);
        lv_obj_set_style_text_color(row.detail, colors.text_disabled, 0);
        lv_obj_set_style_text_color(row.badge, colors.error, 0);
    }
    if (selected >= 0 && selected < static_cast<int>(rows_.size()) && selected != scrolled_to_) {
        lv_obj_scroll_to_view(rows_[static_cast<size_t>(selected)].box,
                              scrolled_to_ < 0 ? LV_ANIM_OFF : LV_ANIM_ON);
        scrolled_to_ = selected;
    }
}

void ProjectsScreen::handle_key(uint32_t key, bool long_pressed) {
    if (long_pressed) {
        return;
    }
    if (confirm_visible()) {
        if (view::keys::classify(key) == view::keys::Action::Enter) {
            hide_confirm();
            view_model().delete_selected_project();
        }
        return;  // everything else is ignored while confirming
    }
    switch (view::keys::classify(key)) {
        case view::keys::Action::Soft5:
            if (view_model().request_delete_selected()) {
                show_confirm();
            }
            break;
        case view::keys::Action::Up:
            view_model().project_move(-1);
            break;
        case view::keys::Action::Down:
            view_model().project_move(1);
            break;
        case view::keys::Action::Enter:
        case view::keys::Action::Right:
        case view::keys::Action::Soft1:
            view_model().open_selected_project();
            break;
        default:
            break;
    }
}

}  // namespace screen
