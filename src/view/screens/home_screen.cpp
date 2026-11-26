#include "home_screen.h"

#include "keys.h"
#include "ui_kit.h"

#include <string>

namespace screen {

HomeScreen::HomeScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
}

void HomeScreen::build_content(lv_obj_t* content) {
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(content, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(content, 8, 0);

    const char* icons[] = {LV_SYMBOL_PLUS, LV_SYMBOL_DIRECTORY};
    const char* titles[] = {"New time lapse", "Open project"};
    for (size_t i = 0; i < rows_.size(); ++i) {
        auto& row = rows_[i];
        row.box = view::ui::box(content, 288, 46);
        lv_obj_set_style_pad_hor(row.box, 12, 0);

        row.icon = view::ui::label(row.box, &lv_font_montserrat_20, icons[i]);
        lv_obj_align(row.icon, LV_ALIGN_LEFT_MID, 0, 0);

        row.title = view::ui::label(row.box, view::ui::font(assets(), 16, true), titles[i]);
        lv_obj_align(row.title, LV_ALIGN_LEFT_MID, 36, -7);

        row.subtitle = view::ui::label(row.box, view::ui::font(assets(), 12));
        lv_obj_align(row.subtitle, LV_ALIGN_LEFT_MID, 36, 10);
    }
    lv_label_set_text(rows_[0].subtitle, "Choose an interval and start");

    soft_keys().set_key(0, LV_SYMBOL_PLUS, "New", view::widgets::SoftKeyTone::Primary);
    soft_keys().set_key(1, LV_SYMBOL_DIRECTORY, "Open");
}

void HomeScreen::refresh() {
    const auto colors = view::palette(view_model().is_dark_mode());
    const int count = view_model().project_count();
    const std::string subtitle =
        count == 0 ? "No projects yet" : std::to_string(count) + (count == 1 ? " project" : " projects");
    lv_label_set_text(rows_[1].subtitle, subtitle.c_str());

    for (size_t i = 0; i < rows_.size(); ++i) {
        const bool selected = static_cast<int>(i) == view_model().home_index();
        view::ui::set_selected(rows_[i].box, selected, colors);
        lv_obj_set_style_text_color(rows_[i].icon, selected ? colors.primary : colors.text, 0);
        lv_obj_set_style_text_color(rows_[i].title, colors.text, 0);
        lv_obj_set_style_text_color(rows_[i].subtitle, colors.text_disabled, 0);
    }
}

void HomeScreen::handle_key(uint32_t key, bool long_pressed) {
    if (long_pressed) {
        return;
    }
    switch (view::keys::classify(key)) {
        case view::keys::Action::Up:
            view_model().home_move(-1);
            break;
        case view::keys::Action::Down:
            view_model().home_move(1);
            break;
        case view::keys::Action::Enter:
        case view::keys::Action::Right:
            view_model().home_activate();
            break;
        case view::keys::Action::Soft1:
            view_model().open_new_lapse();
            break;
        case view::keys::Action::Soft2:
            view_model().open_project_list();
            break;
        default:
            break;
    }
}

}  // namespace screen
