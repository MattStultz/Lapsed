/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "app.h"

#include "application_config.h"
#include "asset_manager.h"
#include "help_popup.h"
#include "logger.h"
#include "linux_input.h"
#include "screenshot_service.h"
#include "screen_manager.h"
#include "base_viewmodel.h"
#include "theme.h"
#include "toast.h"
#include "exit_dialog.h"
#include "screen_power.h"

#include <csignal>
#include <fstream>
#include <vector>

#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>

#if USE_DESKTOP
#include "desktop_simulator_frame.h"
#endif

#if !USE_DESKTOP
#if APP_USE_DRM
#include "src/drivers/display/drm/lv_linux_drm.h"
#else
#include "src/drivers/display/fb/lv_linux_fbdev.h"
#endif
#endif

#ifndef APP_FRAMEBUFFER_DEVICE
#define APP_FRAMEBUFFER_DEVICE "/dev/fb0"
#endif

#ifndef APP_DRM_DEVICE
#define APP_DRM_DEVICE "/dev/dri/card0"
#endif

#ifndef APP_DRM_CONNECTOR_ID
#define APP_DRM_CONNECTOR_ID -1
#endif

#ifndef APP_CONFIG_FILE
#define APP_CONFIG_FILE "lapsed.conf"
#endif

namespace app {
namespace {

void quit_requested_observer(lv_observer_t* observer, lv_subject_t* subject) {
    auto* running = static_cast<bool*>(lv_observer_get_user_data(observer));
    if (running && lv_subject_get_int(subject)) {
        *running = false;
    }
}

struct DarkModePersistence {
    std::string config_path;
    bool last_dark_mode;
};

std::string writable_config_path() {
#if USE_DESKTOP
    return APP_CONFIG_FILE;
#else
    if (const char* xdg_config_home = std::getenv("XDG_CONFIG_HOME")) {
        const std::filesystem::path root(xdg_config_home);
        if (!root.empty() && root.is_absolute()) {
            return (root / "lapsed" / "lapsed.conf").string();
        }
    }
    if (const char* home = std::getenv("HOME")) {
        const std::filesystem::path root(home);
        if (!root.empty() && root.is_absolute()) {
            return (root / ".config" / "lapsed" / "lapsed.conf").string();
        }
    }
    return APP_CONFIG_FILE;
#endif
}

void persist_dark_mode_observer(lv_observer_t* observer, lv_subject_t* subject) {
    auto* persistence = static_cast<DarkModePersistence*>(lv_observer_get_user_data(observer));
    if (!persistence) {
        return;
    }
    const bool dark_mode = lv_subject_get_int(subject) != 0;
    if (dark_mode == persistence->last_dark_mode) {
        return;
    }
    persistence->last_dark_mode = dark_mode;

    ApplicationConfig config;
    config.dark_mode = dark_mode;
    std::string error;
    if (save_application_config(persistence->config_path, config, error)) {
        LOG_INFO("saved config: {} (dark_mode={})",
                 persistence->config_path,
                 config.dark_mode ? "yes" : "no");
    } else {
        LOG_WARN("failed to save config {}: {}", persistence->config_path, error);
    }
}

constexpr uint32_t kScreenOffAfterMs = 60 * 1000;

volatile std::sig_atomic_t g_terminate = 0;

void handle_terminate(int) {
    g_terminate = 1;
}

void install_signal_handlers() {
    struct sigaction action {};
    action.sa_handler = handle_terminate;
    sigemptyset(&action.sa_mask);
    sigaction(SIGTERM, &action, nullptr);
    sigaction(SIGINT, &action, nullptr);
    signal(SIGPIPE, SIG_IGN);
}

view::widgets::ToastTone toast_tone(viewmodel::NoticeTone tone) {
    switch (tone) {
        case viewmodel::NoticeTone::Success: return view::widgets::ToastTone::Success;
        case viewmodel::NoticeTone::Warning: return view::widgets::ToastTone::Warning;
        case viewmodel::NoticeTone::Error:   return view::widgets::ToastTone::Error;
        default:                             return view::widgets::ToastTone::Default;
    }
}

// App-wide keyboard policy. Owns everything that is not page specific:
// screenshot/help shortcuts, ESC (short = back, long = exit), the "time lapse
// is running" exit prompt, the 60 s screen-off timer and any-key wake. All
// remaining keys go to the active screen.
class LapsedController {
public:
    LapsedController(viewmodel::BaseViewModel& view_model, AssetManager& assets, ScreenManager& screens)
        : view_model_(view_model),
          screens_(screens),
          toast_(std::make_unique<view::widgets::Toast>(lv_layer_top(), view_model, assets)),
          help_popup_(std::make_unique<view::widgets::HelpPopup>(lv_layer_top(), view_model, assets)),
          exit_dialog_(std::make_unique<view::widgets::ExitDialog>(lv_layer_top(), view_model, assets)) {
        toast_->build();
        help_popup_->build();
        exit_dialog_->build();

        // Drawn above everything while the backlight is off (and on the
        // desktop simulator, which has no backlight to switch).
        blackout_ = lv_obj_create(lv_layer_top());
        lv_obj_remove_style_all(blackout_);
        lv_obj_set_size(blackout_, LV_PCT(100), LV_PCT(100));
        lv_obj_set_style_bg_color(blackout_, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(blackout_, LV_OPA_COVER, 0);
        lv_obj_add_flag(blackout_, LV_OBJ_FLAG_HIDDEN);

        platform::set_global_key_listener(global_key_listener, this);
        platform::set_key_release_listener(key_release_listener, this);
        notice_observer_ = lv_subject_add_observer(view_model_.notice_subject(), notice_observer_cb, this);
        poll_timer_ = lv_timer_create(poll_timer_cb, 1000, this);
        last_activity_ = lv_tick_get();
    }

    ~LapsedController() {
        if (poll_timer_) {
            lv_timer_delete(poll_timer_);
        }
        if (notice_observer_) {
            lv_observer_remove(notice_observer_);
        }
        platform::clear_key_release_listener(key_release_listener, this);
        platform::clear_global_key_listener(global_key_listener, this);
        platform::screen_power::restore();
    }

private:
    bool handle_key(uint32_t key, bool long_pressed) {
        last_activity_ = lv_tick_get();

        // Any key wakes the screen; that key press does nothing else.
        if (!view_model_.screen_on()) {
            if (!long_pressed) {
                set_screen(true);
                swallowed_key_ = key;
            }
            return true;
        }
        if (key == swallowed_key_) {
            return true;  // long-press of the key that woke us
        }

        if (key == platform::kKeyPrintScreen) {
            if (!long_pressed) {
                take_screenshot();
            }
            return true;
        }
        if (key == platform::kKeyHelp) {
            if (!long_pressed) {
                toast_->hide();
                if (help_popup_->visible()) {
                    help_popup_->hide();
                } else {
                    help_popup_->show(view_model_.current_page());
                }
            }
            return true;
        }
        if (help_popup_->visible()) {
            if (key == LV_KEY_ESC && !long_pressed) {
                help_popup_->hide();
                esc_consumed_ = true;
            }
            return true;
        }

        if (exit_dialog_->visible()) {
            if (long_pressed) {
                return true;
            }
            if (key == '4') {
                view_model_.request_quit();  // capture keeps running in its own session
            } else if (key == '8') {
                view_model_.stop_capture_and_quit();
            } else if (key == LV_KEY_ESC) {
                exit_dialog_->hide();
                esc_consumed_ = true;
            }
            return true;
        }

        if (key == LV_KEY_ESC) {
            if (!long_pressed) {
                esc_down_ = true;   // acted on at release, unless it becomes a long press
                esc_consumed_ = false;
            } else if (esc_down_ && !esc_consumed_) {
                esc_consumed_ = true;
                request_exit();
            }
            return true;
        }

        if (auto* screen = screens_.active_screen()) {
            screen->handle_key(key, long_pressed);
        }
        return true;
    }

    void handle_release(uint32_t key) {
        if (key == swallowed_key_) {
            swallowed_key_ = 0;
            return;
        }
        if (key == LV_KEY_ESC) {
            const bool act = esc_down_ && !esc_consumed_;
            esc_down_ = false;
            esc_consumed_ = false;
            if (act) {
                go_back();
            }
            return;
        }
        if (auto* screen = screens_.active_screen()) {
            screen->handle_release(key);
        }
    }

    void go_back() {
        if (auto* screen = screens_.active_screen(); screen && screen->handle_back()) {
            return;
        }
        const auto page = view_model_.current_page();
        if (page == model::AppPage::Home) {
            request_exit();
        } else if (page == model::AppPage::Project && view_model_.capturing()) {
            exit_dialog_->show();
        } else {
            view_model_.go_back();
        }
    }

    void request_exit() {
        if (view_model_.exit_needs_confirmation()) {
            toast_->hide();
            exit_dialog_->show();
        } else {
            view_model_.request_quit();
        }
    }

    void take_screenshot() {
        const auto result = platform::screenshot::capture_active_screen();
        if (result.success) {
            LOG_INFO("screenshot saved: {}", result.path);
            toast_->show_highlighted("Saved to ", result.path, "", view::widgets::ToastTone::Success, 5200, true);
        } else {
            LOG_WARN("screenshot failed: {}", result.error);
            toast_->show("Screenshot failed: " + result.error, view::widgets::ToastTone::Error, 3200);
        }
    }

    void set_screen(bool on) {
        if (on) {
            lv_obj_add_flag(blackout_, LV_OBJ_FLAG_HIDDEN);
            platform::screen_power::set_display_on(true);
            last_activity_ = lv_tick_get();
        } else {
            help_popup_->hide();
            toast_->hide();
            lv_obj_move_foreground(blackout_);
            lv_obj_remove_flag(blackout_, LV_OBJ_FLAG_HIDDEN);
            lv_refr_now(nullptr);  // paint black before the backlight goes out
            platform::screen_power::set_display_on(false);
        }
        view_model_.set_screen_on(on);
    }

    void poll() {
        view_model_.refresh();
        // Don't blank the screen in the middle of watching an export.
        if (view_model_.current_page() == model::AppPage::Player) {
            last_activity_ = lv_tick_get();
        }
        if (view_model_.screen_on() && lv_tick_elaps(last_activity_) >= kScreenOffAfterMs) {
            LOG_INFO("idle for {} s, turning the screen off", kScreenOffAfterMs / 1000);
            set_screen(false);
        }
    }

    void show_notice() {
        if (!view_model_.screen_on() || view_model_.notice_text().empty()) {
            return;
        }
        toast_->show(view_model_.notice_text(), toast_tone(view_model_.notice_tone()), 3000);
    }

    static bool global_key_listener(uint32_t key, const char*, bool long_pressed, void* user_data) {
        auto* controller = static_cast<LapsedController*>(user_data);
        return controller && controller->handle_key(key, long_pressed);
    }

    static void key_release_listener(uint32_t key, const char*, void* user_data) {
        auto* controller = static_cast<LapsedController*>(user_data);
        if (controller) {
            controller->handle_release(key);
        }
    }

    static void poll_timer_cb(lv_timer_t* timer) {
        auto* controller = static_cast<LapsedController*>(lv_timer_get_user_data(timer));
        if (controller) {
            controller->poll();
        }
    }

    static void notice_observer_cb(lv_observer_t* observer, lv_subject_t*) {
        auto* controller = static_cast<LapsedController*>(lv_observer_get_user_data(observer));
        if (controller && controller->started_) {
            controller->show_notice();
        }
    }

public:
    void mark_started() { started_ = true; }

#if USE_DESKTOP
    // Simulator-only test hook: if LAPSED_SIM_CONTROL names a file, commands
    // appended to it are executed one per tick:
    //   key <k>       press + release (k: esc up down left right enter or a char)
    //   longkey <k>   press, long press (700 ms), release
    //   shot <path>   save a PNG of the screen including overlays
    //   wait <ms>     pause the command queue
    void enable_sim_control() {
        const char* path = std::getenv("LAPSED_SIM_CONTROL");
        if (!path || !path[0]) {
            return;
        }
        sim_control_path_ = path;
        std::ofstream(sim_control_path_, std::ios::trunc).close();
        sim_timer_ = lv_timer_create(sim_timer_cb, 50, this);
        LOG_INFO("simulator control file: {}", sim_control_path_);
    }

private:
    static uint32_t sim_key(const std::string& name) {
        if (name == "esc") return LV_KEY_ESC;
        if (name == "up") return LV_KEY_UP;
        if (name == "down") return LV_KEY_DOWN;
        if (name == "left") return LV_KEY_LEFT;
        if (name == "right") return LV_KEY_RIGHT;
        if (name == "enter") return LV_KEY_ENTER;
        if (name == "help") return platform::kKeyHelp;
        return name.empty() ? 0 : static_cast<uint32_t>(static_cast<unsigned char>(name[0]));
    }

    static void sim_timer_cb(lv_timer_t* timer) {
        auto* self = static_cast<LapsedController*>(lv_timer_get_user_data(timer));
        if (self) {
            self->sim_tick();
        }
    }

    void sim_tick() {
        {
            std::ifstream in(sim_control_path_);
            std::string line;
            bool any = false;
            while (std::getline(in, line)) {
                if (!line.empty()) {
                    sim_queue_.push_back(line);
                    any = true;
                }
            }
            if (any) {
                std::ofstream(sim_control_path_, std::ios::trunc).close();
            }
        }
        if (lv_tick_get() < sim_resume_at_ || sim_queue_.empty()) {
            return;
        }
        const std::string line = sim_queue_.front();
        sim_queue_.erase(sim_queue_.begin());
        const auto space = line.find(' ');
        const std::string command = line.substr(0, space);
        const std::string arg = space == std::string::npos ? "" : line.substr(space + 1);
        if (command == "key") {
            const uint32_t key = sim_key(arg);
            handle_key(key, false);
            handle_release(key);
        } else if (command == "longkey") {
            const uint32_t key = sim_key(arg);
            handle_key(key, false);
            handle_key(key, true);
            handle_release(key);
        } else if (command == "shot") {
            lv_refr_now(nullptr);
            const auto result = platform::screenshot::capture_composited(arg);
            LOG_INFO("sim shot {}: {}", arg, result.success ? "ok" : result.error);
        } else if (command == "wait") {
            sim_resume_at_ = lv_tick_get() + static_cast<uint32_t>(std::atoi(arg.c_str()));
        }
        // Let page switches (deferred via lv_async_call) settle between commands.
        if (sim_resume_at_ < lv_tick_get() + 150) {
            sim_resume_at_ = lv_tick_get() + 150;
        }
    }

    std::string sim_control_path_;
    lv_timer_t* sim_timer_{nullptr};
    std::vector<std::string> sim_queue_;
    uint32_t sim_resume_at_{0};
#endif

private:
    viewmodel::BaseViewModel& view_model_;
    ScreenManager& screens_;
    std::unique_ptr<view::widgets::Toast> toast_;
    std::unique_ptr<view::widgets::HelpPopup> help_popup_;
    std::unique_ptr<view::widgets::ExitDialog> exit_dialog_;
    lv_obj_t* blackout_{nullptr};
    lv_observer_t* notice_observer_{nullptr};
    lv_timer_t* poll_timer_{nullptr};
    uint32_t last_activity_{0};
    uint32_t swallowed_key_{0};
    bool esc_down_{false};
    bool esc_consumed_{false};
    bool started_{false};
};

#if !USE_DESKTOP
// The ST7789V LCD is usually /dev/fb1 (fb0 may be HDMI). Honour the launcher's
// env vars, then look the panel up in /proc/fb.
std::string detect_framebuffer_device() {
    for (const char* name : {"LV_LINUX_FBDEV_DEVICE", "APPLAUNCH_LINUX_FBDEV_DEVICE"}) {
        if (const char* value = std::getenv(name)) {
            if (value[0] != '\0') {
                return value;
            }
        }
    }
    std::ifstream proc_fb("/proc/fb");
    int index = -1;
    std::string driver;
    while (proc_fb >> index >> driver) {
        // Older images name the LCD driver fb_st7789v; current Raspberry Pi
        // OS images expose it through the panel-mipi-dbi(d) driver.
        if (driver.find("st7789") != std::string::npos || driver.find("mipi-dbi") != std::string::npos) {
            return "/dev/fb" + std::to_string(index);
        }
    }
    return APP_FRAMEBUFFER_DEVICE;
}
#endif

}  // namespace

namespace {

#if !USE_DESKTOP
lv_display_t* init_device_display() {
#if APP_USE_DRM
    auto* display = lv_linux_drm_create();
    if (!display) {
        return nullptr;
    }

    if (lv_linux_drm_set_file(display, APP_DRM_DEVICE, APP_DRM_CONNECTOR_ID) != LV_RESULT_OK) {
        lv_display_delete(display);
        return nullptr;
    }

    platform::init_key_input(display);
    return display;
#else
    auto* display = lv_linux_fbdev_create();
    if (!display) {
        return nullptr;
    }

    const std::string framebuffer = detect_framebuffer_device();
    LOG_INFO("using framebuffer {}", framebuffer);
    if (lv_linux_fbdev_set_file(display, framebuffer.c_str()) != LV_RESULT_OK) {
        lv_display_delete(display);
        return nullptr;
    }

    platform::init_key_input(display);
    return display;
#endif
}
#endif

} // namespace

int Application::run() {
    install_signal_handlers();
    logger::Logger::init();
    logger::Logger::set_tag("lapsed");

    lv_init();

    AssetManager assets;
    for (const auto& root : assets.roots()) {
        LOG_INFO("asset root: {}", root.string());
    }

    viewmodel::BaseViewModel view_model;
    const std::string user_config_path = writable_config_path();
    std::string loaded_config_path = APP_CONFIG_FILE;
    if (user_config_path != APP_CONFIG_FILE) {
        std::error_code filesystem_error;
        if (std::filesystem::is_regular_file(user_config_path, filesystem_error)) {
            loaded_config_path = user_config_path;
        }
    }

    ApplicationConfig config;
    std::string config_error;
    if (load_application_config(loaded_config_path, config, config_error)) {
        view_model.set_dark_mode(config.dark_mode);
        LOG_INFO("loaded config: {} (dark_mode={})",
                 loaded_config_path,
                 config.dark_mode ? "yes" : "no");
    } else {
        LOG_WARN("failed to load config {}: {}; using defaults", loaded_config_path, config_error);
    }

#if USE_DESKTOP
    DesktopSimulatorFrame simulator_frame(assets);
    auto* display = simulator_frame.display();
#else
    auto* display = init_device_display();
#endif
    if (!display) {
        LOG_ERROR("failed to initialize display");
        return 1;
    }

    auto* standard_font = assets.load_standard_font(14);
    view::apply_lvgl_theme(display,
                           view_model.is_dark_mode(),
                           standard_font ? standard_font : LV_FONT_DEFAULT);

#if USE_DESKTOP
    simulator_frame.bind_dark_mode(view_model.dark_mode_subject());
#endif

    ScreenManager screen_manager(view_model, assets);
    screen_manager.start();
    LapsedController controller(view_model, assets, screen_manager);
    view_model.start();  // opens a running capture directly, else Home
    controller.mark_started();
#if USE_DESKTOP
    controller.enable_sim_control();
#endif

    DarkModePersistence dark_mode_persistence{user_config_path, view_model.is_dark_mode()};
    auto* dark_mode_observer = lv_subject_add_observer(view_model.dark_mode_subject(),
                                                        persist_dark_mode_observer,
                                                        &dark_mode_persistence);

    bool running = true;
    auto* quit_observer = lv_subject_add_observer(view_model.quit_requested_subject(),
                                                  quit_requested_observer,
                                                  &running);

    LOG_INFO("LVGL app started at {}x{}", lv_display_get_horizontal_resolution(display),
             lv_display_get_vertical_resolution(display));
    while (running && !g_terminate
#if USE_DESKTOP
           && simulator_frame.process_events()
#endif
    ) {
        lv_timer_handler();
        lv_delay_ms(5);
    }

    if (quit_observer) {
        lv_observer_remove(quit_observer);
    }
    if (dark_mode_observer) {
        lv_observer_remove(dark_mode_observer);
    }

    return 0;
}

} // namespace app
