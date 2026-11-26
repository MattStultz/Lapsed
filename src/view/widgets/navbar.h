/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 *
 * Bottom soft-key bar. The CardputerZero screen sits directly above the 4-8
 * number keys, so each of the five slots is centred over its key (x = 49, 105,
 * 161, 217, 273 per the CardputerZero key guide) with a short tick pointing
 * down at it. Screens fill the slots and handle the keys themselves.
 */

#pragma once

#include "base_widget.h"
#include "base_viewmodel.h"

#include <array>

namespace app {
class AssetManager;
}

namespace view::widgets {

enum class SoftKeyTone {
    Normal,
    Primary,
    Danger,
};

class NavBar : public BaseWidgets {
public:
    static constexpr size_t kSlotCount = 5;

    NavBar(lv_obj_t* parent, viewmodel::BaseViewModel& view_model, app::AssetManager& assets);
    ~NavBar() override = default;

    void build() override;

    // slot 0..4 corresponds to keys 4..8. `icon` is an LV_SYMBOL_* string.
    void set_key(size_t slot, const char* icon, const char* label, SoftKeyTone tone = SoftKeyTone::Normal);
    void clear_key(size_t slot);
    void clear_all();

private:
    struct Slot {
        lv_obj_t* box{nullptr};
        lv_obj_t* icon{nullptr};
        lv_obj_t* label{nullptr};
        lv_obj_t* tick{nullptr};
        SoftKeyTone tone{SoftKeyTone::Normal};
    };

    void apply_theme();
    static void theme_observer_cb(lv_observer_t* observer, lv_subject_t* subject);

    viewmodel::BaseViewModel& view_model_;
    app::AssetManager& assets_;
    std::array<Slot, kSlotCount> slots_{};
};

} // namespace view::widgets
