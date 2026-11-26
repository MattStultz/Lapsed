/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "screen_manager.h"

#include "export_screen.h"
#include "home_screen.h"
#include "interval_screen.h"
#include "player_screen.h"
#include "project_screen.h"
#include "projects_screen.h"

namespace app {
namespace {

void flush_requested_page_async(void* user_data) {
    auto* manager = static_cast<ScreenManager*>(user_data);
    if (manager) {
        manager->flush_requested_page();
    }
}

void current_page_observer(lv_observer_t* observer, lv_subject_t* subject) {
    auto* manager = static_cast<ScreenManager*>(lv_observer_get_target(observer));
    if (!manager) {
        return;
    }

    manager->request_page(static_cast<model::AppPage>(lv_subject_get_int(subject)));
}

} // namespace

ScreenManager::ScreenManager(viewmodel::BaseViewModel& view_model, AssetManager& assets)
    : view_model_(view_model), assets_(assets) {}

ScreenManager::~ScreenManager() {
    lv_async_call_cancel(flush_requested_page_async, this);

    if (page_observer_) {
        lv_observer_remove(page_observer_);
        page_observer_ = nullptr;
    }
}

void ScreenManager::start() {
    if (page_observer_) {
        return;
    }

    page_observer_ = lv_subject_add_observer_with_target(view_model_.current_page_subject(),
                                                         current_page_observer,
                                                         this,
                                                         nullptr);
}

void ScreenManager::request_page(model::AppPage page) {
    requested_page_ = page;

    if (page_switch_scheduled_) {
        return;
    }

    // Deferred: never delete the current screen from inside an observer/key callback.
    page_switch_scheduled_ = lv_async_call(flush_requested_page_async, this) == LV_RESULT_OK;
}

void ScreenManager::flush_requested_page() {
    page_switch_scheduled_ = false;

    if (has_loaded_page_ && requested_page_ == loaded_page_) {
        return;
    }
    load_page(requested_page_);
}

lv_obj_t* ScreenManager::current_screen() const {
    return current_screen_ ? current_screen_->root() : nullptr;
}

screen::BaseScreen* ScreenManager::active_screen() const {
    // Only route keys to a screen that matches the page the view model is on.
    if (!current_screen_ || page_switch_scheduled_ || loaded_page_ != view_model_.current_page()) {
        return nullptr;
    }
    return current_screen_.get();
}

void ScreenManager::load_page(model::AppPage page) {
    std::unique_ptr<screen::BaseScreen> next;
    switch (page) {
        case model::AppPage::Home:
            next = std::make_unique<screen::HomeScreen>(view_model_, assets_);
            break;
        case model::AppPage::Projects:
            next = std::make_unique<screen::ProjectsScreen>(view_model_, assets_);
            break;
        case model::AppPage::Interval:
            next = std::make_unique<screen::IntervalScreen>(view_model_, assets_);
            break;
        case model::AppPage::Project:
            next = std::make_unique<screen::ProjectScreen>(view_model_, assets_);
            break;
        case model::AppPage::Export:
            next = std::make_unique<screen::ExportScreen>(view_model_, assets_);
            break;
        case model::AppPage::Player:
            next = std::make_unique<screen::PlayerScreen>(view_model_, assets_);
            break;
    }
    if (!next || !next->root()) {
        return;
    }

    lv_screen_load(next->root());
    current_screen_ = std::move(next);
    loaded_page_ = page;
    has_loaded_page_ = true;
}

} // namespace app
