/*
 * Lapsed — time lapse photography for CardputerZero.
 *
 * One executable, three roles:
 *   lapsed                               the LVGL user interface
 *   lapsed --capture <project-dir>       background capture worker
 *   lapsed --export <project-dir> <gif|mp4> <fps>   background export worker
 */

#include "app.h"
#include "capture_service.h"
#include "export_service.h"

#include <cstdlib>
#include <string>

int main(int argc, char** argv) {
    if (argc >= 3 && std::string(argv[1]) == "--capture") {
        return platform::capture::run_worker(argv[2]);
    }
    if (argc >= 5 && std::string(argv[1]) == "--export") {
        return platform::exporter::run_worker(argv[2], argv[3], std::atoi(argv[4]));
    }

    app::Application application;
    return application.run();
}
