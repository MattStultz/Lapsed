/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "navbar.h"

#include "asset_manager.h"
#include "bindings.h"
#include "theme.h"

namespace view::widgets {
namespace {

constexpr std::array<int32_t, NavBar::kSlotCount> kSlotCentersX = {49, 105, 161, 217, 273};
constexpr int32_t kSlotWidth = 56;
constexpr int32_t kSlotHeight = 20;
// The guide's recommended icon centre is y = 153; the bar starts at y = 140.
constexpr int32_t kSlotTop = 153 - (kScreenHeight - kNavBarHeight) - kSlotHeight / 2;

}  // namespace

NavBar::NavBar(lv_obj_t* parent, viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseWidgets(parent), view_model_(view_model), assets_(assets) {}

void NavBar::build() {
    if (core_obj_) {
        return;
    }

    core_obj_ = lv_obj_create(parent_);
    lv_obj_remove_style_all(core_obj_);
    lv_obj_set_size(core_obj_, LV_PCT(100), kNavBarHeight);
    lv_obj_align(core_obj_, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_clear_flag(core_obj_, LV_OBJ_FLAG_SCROLLABLE);
    reactive::bind_theme(core_obj_, view_model_.dark_mode_subject(), reactive::ThemeRole::Bar);

    const lv_font_t* label_font = assets_.load_standard_font(12);
    if (!label_font) {
        label_font = &lv_font_montserrat_12;
    }

    for (size_t i = 0; i < slots_.size(); ++i) {
        auto& slot = slots_[i];
        slot.box = lv_obj_create(core_obj_);
        lv_obj_remove_style_all(slot.box);
        lv_obj_set_size(slot.box, kSlotWidth, kSlotHeight);
        lv_obj_set_pos(slot.box, kSlotCentersX[i] - kSlotWidth / 2, kSlotTop);
        lv_obj_clear_flag(slot.box, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_radius(slot.box, 4, 0);
        lv_obj_set_flex_flow(slot.box, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(slot.box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(slot.box, 3, 0);

        slot.icon = lv_label_create(slot.box);
        lv_obj_set_style_text_font(slot.icon, &lv_font_montserrat_12, 0);

        slot.label = lv_label_create(slot.box);
        lv_obj_set_style_text_font(slot.label, label_font, 0);

        slot.tick = lv_obj_create(core_obj_);
        lv_obj_remove_style_all(slot.tick);
        lv_obj_set_size(slot.tick, 2, 4);
        lv_obj_set_pos(slot.tick, kSlotCentersX[i] - 1, kNavBarHeight - 4);
        lv_obj_set_style_bg_opa(slot.tick, LV_OPA_COVER, 0);

        lv_obj_add_flag(slot.box, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(slot.tick, LV_OBJ_FLAG_HIDDEN);
    }

    lv_subject_add_observer_obj(view_model_.dark_mode_subject(), theme_observer_cb, core_obj_, this);
    apply_theme();
}

void NavBar::set_key(size_t slot_index, const char* icon, const char* label, SoftKeyTone tone) {
    if (slot_index >= slots_.size() || !slots_[slot_index].box) {
        return;
    }
    auto& slot = slots_[slot_index];
    slot.tone = tone;
    lv_label_set_text(slot.icon, icon ? icon : "");
    if (!icon || !icon[0]) {
        lv_obj_add_flag(slot.icon, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(slot.icon, LV_OBJ_FLAG_HIDDEN);
    }
    lv_label_set_text(slot.label, label ? label : "");
    lv_obj_remove_flag(slot.box, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(slot.tick, LV_OBJ_FLAG_HIDDEN);
    apply_theme();
}

void NavBar::clear_key(size_t slot_index) {
    if (slot_index >= slots_.size() || !slots_[slot_index].box) {
        return;
    }
    lv_obj_add_flag(slots_[slot_index].box, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(slots_[slot_index].tick, LV_OBJ_FLAG_HIDDEN);
}

void NavBar::clear_all() {
    for (size_t i = 0; i < slots_.size(); ++i) {
        clear_key(i);
    }
}

void NavBar::apply_theme() {
    const auto colors = view::palette(view_model_.is_dark_mode());
    for (auto& slot : slots_) {
        if (!slot.box) {
            continue;
        }
        lv_color_t accent = colors.text;
        if (slot.tone == SoftKeyTone::Primary) {
            accent = colors.primary;
        } else if (slot.tone == SoftKeyTone::Danger) {
            accent = colors.error;
        }
        lv_obj_set_style_bg_color(slot.box, accent, 0);
        lv_obj_set_style_bg_opa(slot.box, slot.tone == SoftKeyTone::Normal ? LV_OPA_10 : LV_OPA_20, 0);
        lv_obj_set_style_text_color(slot.icon, accent, 0);
        lv_obj_set_style_text_color(slot.label, slot.tone == SoftKeyTone::Normal ? colors.text : accent, 0);
        lv_obj_set_style_bg_color(slot.tick, accent, 0);
    }
}

void NavBar::theme_observer_cb(lv_observer_t* observer, lv_subject_t*) {
    auto* bar = static_cast<NavBar*>(lv_observer_get_user_data(observer));
    if (bar) {
        bar->apply_theme();
    }
}

} // namespace view::widgets
