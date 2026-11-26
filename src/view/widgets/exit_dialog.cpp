#include "exit_dialog.h"

#include "base_viewmodel.h"
#include "theme.h"
#include "ui_kit.h"

namespace view::widgets {

ExitDialog::ExitDialog(lv_obj_t* parent, viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseWidgets(parent), view_model_(view_model), assets_(assets) {}

void ExitDialog::build() {
    if (core_obj_ || !parent_) {
        return;
    }
    core_obj_ = view::ui::box(parent_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(core_obj_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(core_obj_, LV_OPA_60, 0);

    panel_ = view::ui::box(core_obj_, 292, 128);
    lv_obj_center(panel_);
    lv_obj_set_style_radius(panel_, 8, 0);
    lv_obj_set_style_bg_opa(panel_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(panel_, 1, 0);

    title_ = view::ui::label(panel_, view::ui::font(assets_, 16, true), LV_SYMBOL_VIDEO "  Time lapse is running");
    lv_obj_align(title_, LV_ALIGN_TOP_LEFT, 14, 10);

    body_ = view::ui::label(panel_, view::ui::font(assets_, 12),
                            "Keep taking photos in the background\nafter Lapsed closes?");
    lv_obj_align(body_, LV_ALIGN_TOP_LEFT, 14, 36);

    // Option labels sit roughly above the 4 and 8 keys they refer to.
    keep_ = view::ui::label(panel_, view::ui::font(assets_, 12, true), "[4] Keep running");
    lv_obj_align(keep_, LV_ALIGN_BOTTOM_LEFT, 14, -26);
    stop_ = view::ui::label(panel_, view::ui::font(assets_, 12, true), "[8] Stop capture");
    lv_obj_align(stop_, LV_ALIGN_BOTTOM_RIGHT, -14, -26);
    cancel_ = view::ui::label(panel_, view::ui::font(assets_, 10), "ESC  cancel");
    lv_obj_align(cancel_, LV_ALIGN_BOTTOM_MID, 0, -8);

    hide();
}

void ExitDialog::show() {
    if (!core_obj_) {
        build();
    }
    apply_theme();
    lv_obj_move_foreground(core_obj_);
    lv_obj_remove_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
}

void ExitDialog::hide() {
    if (core_obj_ && lv_obj_is_valid(core_obj_)) {
        lv_obj_add_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
    }
}

bool ExitDialog::visible() const {
    return core_obj_ && lv_obj_is_valid(core_obj_) && !lv_obj_has_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
}

void ExitDialog::apply_theme() {
    const auto colors = view::palette(view_model_.is_dark_mode());
    lv_obj_set_style_bg_color(panel_, colors.surface, 0);
    lv_obj_set_style_border_color(panel_, colors.border, 0);
    lv_obj_set_style_text_color(title_, colors.error, 0);
    lv_obj_set_style_text_color(body_, colors.text, 0);
    lv_obj_set_style_text_color(keep_, colors.primary, 0);
    lv_obj_set_style_text_color(stop_, colors.error, 0);
    lv_obj_set_style_text_color(cancel_, colors.text_disabled, 0);
}

}  // namespace view::widgets
