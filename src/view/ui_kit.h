/*
 * Small LVGL helpers shared by the Lapsed screens.
 */

#pragma once

#include "asset_manager.h"
#include "theme.h"

#include "lvgl.h"

#include <cstdint>

namespace view::ui {

// Device: Noto Sans CJK via FreeType (with Montserrat fallback for LV_SYMBOL
// glyphs). Desktop: the nearest built-in Montserrat size.
inline const lv_font_t* font(app::AssetManager& assets, uint32_t size, bool bold = false) {
    const lv_font_t* loaded = assets.load_standard_font(
        size, bold ? app::StandardFontWeight::Bold : app::StandardFontWeight::Regular);
    if (loaded) {
        return loaded;
    }
    if (size <= 10) return &lv_font_montserrat_10;
    if (size <= 12) return &lv_font_montserrat_12;
    if (size <= 14) return &lv_font_montserrat_14;
    if (size <= 16) return &lv_font_montserrat_16;
    if (size <= 18) return &lv_font_montserrat_18;
    if (size <= 20) return &lv_font_montserrat_20;
    if (size <= 24) return &lv_font_montserrat_24;
    return &lv_font_montserrat_28;
}

inline lv_obj_t* box(lv_obj_t* parent, int32_t w, int32_t h) {
    auto* obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, w, h);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

inline lv_obj_t* label(lv_obj_t* parent, const lv_font_t* f, const char* text = "") {
    auto* obj = lv_label_create(parent);
    lv_obj_set_style_text_font(obj, f, 0);
    lv_label_set_text(obj, text);
    return obj;
}

// Highlight used for the selected row / focused field.
inline void set_selected(lv_obj_t* obj, bool selected, const ThemePalette& colors) {
    lv_obj_set_style_radius(obj, 6, 0);
    lv_obj_set_style_border_width(obj, selected ? 2 : 1, 0);
    lv_obj_set_style_border_color(obj, selected ? colors.primary : colors.border, 0);
    lv_obj_set_style_bg_color(obj, selected ? colors.primary : colors.button, 0);
    lv_obj_set_style_bg_opa(obj, selected ? LV_OPA_20 : LV_OPA_COVER, 0);
}

}  // namespace view::ui
