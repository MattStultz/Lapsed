/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

namespace model {

enum class AppPage {
    Home     = 0,  // New time lapse / Open project
    Projects = 1,  // list of existing projects
    Interval = 2,  // choose the capture interval for a new project
    Project  = 3,  // live view of one project: Start / Export / Stop
    Export   = 4,  // pick frame rate, export GIF or MP4
    Player   = 5,  // play the project's exported GIF/MP4 files
};

class BaseModel {
public:
    const char* app_title() const;

    bool dark_mode() const;
    void set_dark_mode(bool enabled);
    void toggle_dark_mode();

    AppPage current_page() const;
    void set_current_page(AppPage page);

private:
    bool dark_mode_ = true;
    AppPage current_page_ = AppPage::Home;
};

} // namespace model
