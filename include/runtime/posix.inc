#include <execinfo.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/stat.h>
#ifdef __linux__
#include <sys/mman.h>
#endif
#include <sys/wait.h>

#include <cerrno>
extern char** environ;
#include <unistd.h>

namespace annotest_platform {
std::int64_t captured_size(std::FILE* file) {
  struct stat info;
  return ::fstat(::fileno(file), &info) == 0 ? info.st_size : -1;
}

void debugger_break() {
  ::raise(SIGTRAP);
}

static int anonymous_file() {
#if defined(__linux__) && defined(MFD_CLOEXEC)
  // Anonymous, seekable storage without directory operations. Keep the file
  // fallback for older kernels and sandboxes that disallow memfd_create.
  return ::memfd_create("annotest", MFD_CLOEXEC);
#else
  return -1;
#endif
}

int open_capture() {
  if (int fd = anonymous_file(); fd >= 0) return fd;
  auto* file = std::tmpfile();
  if (!file) return -1;
  int fd = ::fcntl(::fileno(file), F_DUPFD_CLOEXEC, 0);
  std::fclose(file);
  return fd;
}

std::string read_capture(int fd) {
  // The test may have repositioned the descriptor. Probe at offset zero
  // without allocating or querying metadata for silent tests.
  auto read_at = [fd](char* data, std::size_t length, std::size_t offset) {
    ssize_t n;
    do {
      n = ::pread(fd, data, length, offset);
    } while (n < 0 && errno == EINTR);
    return n;
  };
  char buffer[4096];
  auto first = read_at(buffer, sizeof(buffer), 0);
  if (first <= 0) return {};
  std::string result;
  struct stat info;
  if (first == sizeof(buffer) && ::fstat(fd, &info) == 0 && info.st_size >= first) {
    // Read large captures directly into their final allocation.
    auto fill = [&](char* data, std::size_t size) {
      std::memcpy(data, buffer, first);
      auto used = static_cast<std::size_t>(first);
      while (used < size) {
        auto n = read_at(data + used, size - used, used);
        if (n <= 0) break;
        used += n;
      }
      return used;
    };
#ifdef __cpp_lib_string_resize_and_overwrite
    result.resize_and_overwrite(info.st_size, fill);
#else
    // The standalone platform target also supports pre-C++23 libraries.
    result.resize(info.st_size);
    result.resize(fill(result.data(), result.size()));
#endif
  } else {
    result.assign(buffer, first);
  }
  // Handle short reads, failed size queries and concurrently appended data.
  for (;;) {
    auto n = read_at(buffer, sizeof(buffer), result.size());
    if (n <= 0) return result;
    result.append(buffer, n);
  }
}

std::FILE* temporary_file() {
  if (int fd = anonymous_file(); fd >= 0) {
    if (auto* file = ::fdopen(fd, "w+b")) return file;
    ::close(fd);
  }
  return std::tmpfile();
}
#ifdef __linux__
// The runner serializes capture. Only reuse a saved console if both
// descriptors still share the same open file description. Listeners can
// redirect either stream between tests, including back to the same inode.
static int console_cache[2] = {-1, -1};

int save_console(int fd) {
  auto& cached = console_cache[fd - 1];
  if (cached >= 0) {
    int saved = cached;
    cached = -1;
#ifdef F_DUPFD_QUERY
    if (::fcntl(fd, F_DUPFD_QUERY, saved) == 1) return saved;
#endif
    ::close(saved);
  }
  int saved = duplicate(fd);
  if (saved >= 0 && ::fcntl(saved, F_SETFD, FD_CLOEXEC) < 0) {
    ::close(saved);
    return -1;
  }
  return saved;
}

void release_console(int saved, int fd) {
#ifdef F_DUPFD_QUERY
  auto& cached = console_cache[fd - 1];
  if (cached < 0) {
    cached = saved;
    return;
  }
#endif
  ::close(saved);
}

void clear_console_cache() {
  for (auto& saved : console_cache) {
    if (saved >= 0) ::close(saved);
    saved = -1;
  }
}
#endif

int duplicate(int fd) { return ::dup(fd); }
int redirect(int source, int destination) { return ::dup2(source, destination); }
int close_descriptor(int fd) { return ::close(fd); }
int descriptor(std::FILE* stream) { return ::fileno(stream); }
standard_handles save_standard_handles() { return {}; }
void restore_standard_handles(standard_handles) {}
void sync_standard_handles() {}
std::string capture_stacktrace() {
  void* frames[32];
  int count = ::backtrace(frames, 32);
  char** symbols = ::backtrace_symbols(frames, count);
  std::string result;
  if (symbols) {
    for (int i = 1; i < count; ++i) {
      result += symbols[i];
      result += '\n';
    }
    std::free(symbols);
  }
  return result;
}
std::vector<std::string> utf8_arguments(int, char**) { return {}; }
void configure_death_child(unsigned, std::uintptr_t) {}
bool configure_death_child(std::string_view, std::uintptr_t) { return false; }
bool death_callable_active() { return false; }
bool death_child_active() { return false; }
void reset_death_ordinal() {}
bool enter_death_child() { return false; }
death_result spawn_death_child(std::string_view) { return {false, "Not a Windows backend"}; }

process_result run_process(const std::vector<std::string>& arguments, const std::string& output,
                           const std::string& error, double timeout_seconds) {
  if (arguments.empty()) return {-1, false, "Missing executable"};
  std::vector<char*> argv;
  for (const auto& argument : arguments) argv.push_back(const_cast<char*>(argument.c_str()));
  argv.push_back(nullptr);
  posix_spawn_file_actions_t files;
  if (posix_spawn_file_actions_init(&files)) return {-1, false, "Cannot configure worker output"};
  struct files_guard {
    posix_spawn_file_actions_t* p;
    ~files_guard() { posix_spawn_file_actions_destroy(p); }
  } clean_files{&files};
  if (posix_spawn_file_actions_addopen(&files, STDOUT_FILENO, output.c_str(),
                                       O_WRONLY | O_CREAT | O_TRUNC, 0600) ||
      posix_spawn_file_actions_addopen(&files, STDERR_FILENO, error.c_str(),
                                       O_WRONLY | O_CREAT | O_TRUNC, 0600))
    return {-1, false, "Cannot redirect worker output"};
  posix_spawnattr_t attributes;
  if (posix_spawnattr_init(&attributes)) return {-1, false, "Cannot configure worker process"};
  struct attr_guard {
    posix_spawnattr_t* p;
    ~attr_guard() { posix_spawnattr_destroy(p); }
  } clean_attr{&attributes};
  posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP);
  posix_spawnattr_setpgroup(&attributes, 0);
  pid_t child;
  int error_code = posix_spawnp(&child, argv[0], &files, &attributes, argv.data(), environ);
  if (error_code)
    return {-1, false, std::string("Cannot start test worker: ") + std::strerror(error_code)};
  auto started = std::chrono::steady_clock::now();
  int status = 0;
  for (;;) {
    auto waited = ::waitpid(child, &status, WNOHANG);
    if (waited == child) break;
    if (waited < 0 && errno != EINTR) {
      ::kill(-child, SIGKILL);
      while (::waitpid(child, &status, 0) < 0 && errno == EINTR) {
      }
      return {-1, false, "Cannot wait for test worker"};
    }
    if (timeout_seconds > 0 &&
        std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count() >=
            timeout_seconds) {
      ::kill(-child, SIGKILL);
      while (::waitpid(child, &status, 0) < 0 && errno == EINTR) {
      }
      return {1, true, "Test deadline exceeded"};
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  // Also clean up descendants left behind by a completed worker.
  ::kill(-child, SIGKILL);
  if (WIFSIGNALED(status))
    return {128 + WTERMSIG(status), false,
            "Test worker terminated by signal " + std::to_string(WTERMSIG(status))};
  return {WEXITSTATUS(status), false, {}};
}
}  // namespace annotest_platform
