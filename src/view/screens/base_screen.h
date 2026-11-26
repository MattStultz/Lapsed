/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "navbar.h"
#include "base_viewmodel.h"
#include "titlebar.h"
#include "lvgl.h"

#include <cstdint>
#include <memory>

namespace app {
class AssetManager;
}

namespace screen {

class BaseScreen {
public:
    BaseScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);
    virtual ~BaseScreen();

    BaseScreen(const BaseScreen&) = delete;
    BaseScreen& operator=(const BaseScreen&) = delete;

    void init();
    lv_obj_t* root() const;

    // Keys not consumed by the app-level shortcut controller. ESC is handled
    // by the controller (short = back, long = exit), never passed here.
    virtual void handle_key(uint32_t key, bool long_pressed) = 0;
    virtual void handle_release(uint32_t key) { (void)key; }
    // Short ESC. Return true to consume it (e.g. to close a dialog) instead of
    // the default navigation.
    virtual bool handle_back() { return false; }

protected:
    virtual void build_content(lv_obj_t* content) = 0;
    // Re-read view-model state; called after build and on every revision.
    virtual void refresh() = 0;

    viewmodel::BaseViewModel& view_model();
    app::AssetManager& assets();
    view::widgets::NavBar& soft_keys();

private:
    static void revision_observer_cb(lv_observer_t* observer, lv_subject_t* subject);

    viewmodel::BaseViewModel& view_model_;
    app::AssetManager& assets_;
    lv_obj_t* root_{nullptr};
    lv_obj_t* content_{nullptr};
    std::unique_ptr<view::widgets::TitleBar> title_bar_;
    std::unique_ptr<view::widgets::NavBar> nav_bar_;
};

} // namespace screen
