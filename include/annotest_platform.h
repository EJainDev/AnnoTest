#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace annotest_platform {
std::FILE* temporary_file();
#ifndef _WIN32
int open_capture();
std::string read_capture(int fd);
#endif
std::int64_t captured_size(std::FILE* file);
int duplicate(int descriptor);
int close_descriptor(int descriptor);
#ifdef __linux__
int save_console(int fd);
void release_console(int saved, int fd);
void clear_console_cache();
#else
inline int save_console(int fd) { return duplicate(fd); }
inline void release_console(int saved, int) { close_descriptor(saved); }
#endif
int redirect(int source, int destination);
int descriptor(std::FILE* stream);
struct standard_handles {
  std::uintptr_t output = 0;
  std::uintptr_t error = 0;
  int output_descriptor = -1;
  int error_descriptor = -1;
};
standard_handles save_standard_handles();
void restore_standard_handles(standard_handles saved);
void sync_standard_handles();
std::string capture_stacktrace();
void debugger_break();
std::vector<std::string> utf8_arguments(int argc, char** argv);

struct death_result {
  bool died;
  std::string detail;
  int exit_code = -1, signal = 0;
  bool reached = false;
};
// Internal re-execution protocol, used only on Windows.
void configure_death_child(unsigned ordinal, std::uintptr_t ready_handle);
bool configure_death_child(std::string_view path, std::uintptr_t ready_handle);
bool death_callable_active();
bool death_child_active();
void reset_death_ordinal();
bool enter_death_child();
death_result spawn_death_child(std::string_view name);
}  // namespace annotest_platform

namespace annotest_platform {
struct process_result {
  int exit_code = -1;
  bool timed_out = false;
  std::string detail;
};
process_result run_process(const std::vector<std::string>& arguments, const std::string& output,
                           const std::string& error, double timeout_seconds);
}  // namespace annotest_platform
