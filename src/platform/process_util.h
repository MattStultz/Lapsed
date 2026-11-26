/*
 * Small POSIX helpers for Lapsed's detached worker processes.
 */

#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace platform::proc {

// Absolute path of the running executable (used to re-exec as a worker).
std::string self_executable_path();

// Starts `args` (args[0] = program path) fully detached from this process:
// new session (so it survives the launcher killing our process group),
// stdin from /dev/null, stdout/stderr appended to `log_path`.
//
// On the device, when `unit_name` is given, the process is started as a
// transient systemd user unit (`systemd-run --user`) instead. That keeps it
// out of APPLaunch's process tree: APPLaunch is a child subreaper that never
// reaps adopted processes (they linger as <defunct>), and restarting
// APPLaunch.service would otherwise kill the worker too. Falls back to the
// plain double fork if systemd-run is unavailable.
bool spawn_detached(const std::vector<std::string>& args,
                    const std::filesystem::path& log_path,
                    std::string* error = nullptr,
                    const std::string& unit_name = {});

// Takes an exclusive, non-blocking flock on `lock_file`. Returns the open fd
// (keep it open to hold the lock) or -1 if another process holds it.
int try_lock_exclusive(const std::filesystem::path& lock_file);

// True while some live process holds an exclusive flock on `lock_file`.
bool is_locked(const std::filesystem::path& lock_file);

// Looks `name` up on $PATH (plus common system dirs).
bool find_program(const std::string& name, std::string& out_path);

// Runs a command to completion, killing it after `timeout_ms` or as soon as
// `*cancel` becomes non-zero. Returns the exit code, or -1 on spawn failure /
// timeout / cancel / signal.
int run_command(const std::vector<std::string>& args,
                int timeout_ms,
                const volatile int* cancel = nullptr);

// Spawns `args` with its stdout connected to a non-blocking pipe (returned in
// `out_fd`); stderr is inherited. Returns the child pid or -1.
int spawn_with_stdout_pipe(const std::vector<std::string>& args, int& out_fd);

// Sends SIGTERM, waits up to `grace_ms`, then SIGKILLs and reaps `pid`.
// Returns the exit code if it exited normally, else -1.
int terminate_and_reap(int pid, int grace_ms);

// Non-blocking reap. Returns true (and the exit code, -1 if signalled) once
// the child has exited.
bool try_reap(int pid, int& exit_code);

bool process_alive(int pid);

}  // namespace platform::proc
