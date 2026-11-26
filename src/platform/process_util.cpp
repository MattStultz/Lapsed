#include "process_util.h"

#include <cerrno>
#include <chrono>
#include <climits>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <thread>

#include <fcntl.h>
#include <spawn.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

extern char** environ;

namespace platform::proc {
namespace fs = std::filesystem;

std::string self_executable_path() {
#if defined(__APPLE__)
    char buffer[PATH_MAX] = {};
    uint32_t size = sizeof(buffer);
    if (_NSGetExecutablePath(buffer, &size) == 0) {
        std::error_code ec;
        const auto resolved = fs::canonical(buffer, ec);
        return ec ? std::string(buffer) : resolved.string();
    }
    return {};
#else
    char buffer[PATH_MAX] = {};
    const ssize_t length = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
    if (length > 0) {
        buffer[length] = '\0';
        return buffer;
    }
    return {};
#endif
}

namespace {

#if !USE_DESKTOP
std::string sanitize_unit(const std::string& name) {
    std::string out;
    for (const char ch : name) {
        const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
                        ch == '-' || ch == '_' || ch == '.';
        out += ok ? ch : '_';
    }
    return out;
}

bool spawn_with_systemd_run(const std::vector<std::string>& args,
                            const fs::path& log_path,
                            const std::string& unit_name) {
    std::string systemd_run;
    if (!find_program("systemd-run", systemd_run)) {
        return false;
    }
    // The launcher normally provides these; fill them in if it didn't.
    const std::string runtime_dir = "/run/user/" + std::to_string(getuid());
    if (!std::getenv("XDG_RUNTIME_DIR") && access(runtime_dir.c_str(), F_OK) == 0) {
        setenv("XDG_RUNTIME_DIR", runtime_dir.c_str(), 0);
    }
    if (!std::getenv("DBUS_SESSION_BUS_ADDRESS") && std::getenv("XDG_RUNTIME_DIR")) {
        const std::string bus = std::string("unix:path=") + std::getenv("XDG_RUNTIME_DIR") + "/bus";
        setenv("DBUS_SESSION_BUS_ADDRESS", bus.c_str(), 0);
    }
    std::vector<std::string> command = {
        systemd_run, "--user", "--quiet", "--collect",
        "--unit=" + sanitize_unit(unit_name),
        "-p", "StandardOutput=append:" + log_path.string(),
        "-p", "StandardError=append:" + log_path.string(),
        "--",
    };
    command.insert(command.end(), args.begin(), args.end());
    return run_command(command, 10000) == 0;
}
#endif

}  // namespace

bool spawn_detached(const std::vector<std::string>& args,
                    const fs::path& log_path,
                    std::string* error,
                    const std::string& unit_name) {
    if (args.empty()) {
        if (error) *error = "no command";
        return false;
    }
#if !USE_DESKTOP
    if (!unit_name.empty() && spawn_with_systemd_run(args, log_path, unit_name)) {
        return true;
    }
#else
    (void)unit_name;
#endif

    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (const auto& arg : args) {
        argv.push_back(const_cast<char*>(arg.c_str()));
    }
    argv.push_back(nullptr);
    const std::string log = log_path.string();

    const pid_t child = fork();
    if (child < 0) {
        if (error) *error = std::string("fork failed: ") + std::strerror(errno);
        return false;
    }
    if (child == 0) {
        // Intermediate child: start a new session, then fork again so the
        // worker is not a session leader and is reparented away from us.
        setsid();
        signal(SIGHUP, SIG_IGN);
        const pid_t grandchild = fork();
        if (grandchild != 0) {
            _exit(grandchild < 0 ? 1 : 0);
        }

        const int null_fd = open("/dev/null", O_RDONLY);
        if (null_fd >= 0) {
            dup2(null_fd, STDIN_FILENO);
            close(null_fd);
        }
        const int log_fd = open(log.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (log_fd >= 0) {
            dup2(log_fd, STDOUT_FILENO);
            dup2(log_fd, STDERR_FILENO);
            close(log_fd);
        }
        // Do not leak the UI's framebuffer / evdev descriptors into the worker.
        const long max_fd = sysconf(_SC_OPEN_MAX);
        for (int fd = 3; fd < (max_fd > 0 ? max_fd : 1024); ++fd) {
            close(fd);
        }
        signal(SIGINT, SIG_DFL);
        signal(SIGTERM, SIG_DFL);
        execv(argv[0], argv.data());
        _exit(127);
    }

    int status = 0;
    while (waitpid(child, &status, 0) < 0 && errno == EINTR) {
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        if (error) *error = "failed to start background process";
        return false;
    }
    return true;
}

int try_lock_exclusive(const fs::path& lock_file) {
    const int fd = open(lock_file.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (fd < 0) {
        return -1;
    }
    if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

bool is_locked(const fs::path& lock_file) {
    const int fd = open(lock_file.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return false;  // no lock file: nobody ever held it
    }
    const bool locked = flock(fd, LOCK_SH | LOCK_NB) != 0 && errno == EWOULDBLOCK;
    close(fd);  // also releases our shared lock if we got it
    return locked;
}

bool find_program(const std::string& name, std::string& out_path) {
    std::string search = "/usr/bin:/bin:/usr/local/bin:/opt/homebrew/bin";
    if (const char* path = std::getenv("PATH")) {
        search = std::string(path) + ":" + search;
    }
    size_t start = 0;
    while (start <= search.size()) {
        const size_t end = search.find(':', start);
        const std::string dir = search.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (!dir.empty()) {
            const std::string candidate = dir + "/" + name;
            if (access(candidate.c_str(), X_OK) == 0) {
                out_path = candidate;
                return true;
            }
        }
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }
    return false;
}

int run_command(const std::vector<std::string>& args, int timeout_ms, const volatile int* cancel) {
    if (args.empty()) {
        return -1;
    }
    std::vector<char*> argv;
    for (const auto& arg : args) {
        argv.push_back(const_cast<char*>(arg.c_str()));
    }
    argv.push_back(nullptr);

    pid_t pid = 0;
    if (posix_spawn(&pid, argv[0], nullptr, nullptr, argv.data(), environ) != 0) {
        return -1;
    }

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    while (true) {
        int status = 0;
        const pid_t done = waitpid(pid, &status, WNOHANG);
        if (done == pid) {
            return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        }
        if (done < 0 && errno != EINTR) {
            return -1;
        }
        if (std::chrono::steady_clock::now() >= deadline || (cancel && *cancel)) {
            terminate_and_reap(pid, 500);
            return -1;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

int spawn_with_stdout_pipe(const std::vector<std::string>& args, int& out_fd) {
    out_fd = -1;
    if (args.empty()) {
        return -1;
    }
    int fds[2] = {-1, -1};
    if (pipe(fds) != 0) {
        return -1;
    }
    std::vector<char*> argv;
    for (const auto& arg : args) {
        argv.push_back(const_cast<char*>(arg.c_str()));
    }
    argv.push_back(nullptr);

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, fds[1], STDOUT_FILENO);
    posix_spawn_file_actions_addclose(&actions, fds[0]);
    posix_spawn_file_actions_addclose(&actions, fds[1]);
    pid_t pid = 0;
    const int rc = posix_spawn(&pid, argv[0], &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    close(fds[1]);
    if (rc != 0) {
        close(fds[0]);
        return -1;
    }
    fcntl(fds[0], F_SETFL, fcntl(fds[0], F_GETFL) | O_NONBLOCK);
    fcntl(fds[0], F_SETFD, FD_CLOEXEC);
    out_fd = fds[0];
    return pid;
}

int terminate_and_reap(int pid, int grace_ms) {
    if (pid <= 0) {
        return -1;
    }
    kill(pid, SIGTERM);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(grace_ms);
    int status = 0;
    while (std::chrono::steady_clock::now() < deadline) {
        const pid_t done = waitpid(pid, &status, WNOHANG);
        if (done == pid) {
            return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        }
        if (done < 0 && errno != EINTR) {
            return -1;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    kill(pid, SIGKILL);
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
    }
    return -1;
}

bool try_reap(int pid, int& exit_code) {
    int status = 0;
    const pid_t done = waitpid(pid, &status, WNOHANG);
    if (done == pid) {
        exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        return true;
    }
    if (done < 0 && errno == ECHILD) {
        exit_code = -1;
        return true;
    }
    return false;
}

bool process_alive(int pid) {
    return pid > 0 && (kill(pid, 0) == 0 || errno == EPERM);
}

}  // namespace platform::proc
