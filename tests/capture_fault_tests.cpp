#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <string>

#include "annotest_platform.h"

namespace {
enum class Fault { none, permanent, duplicate_fd, set_flags, interrupt, short_read, short_size, stat_error, early_eof, stream };
Fault pending = Fault::none;
int target = -1;
bool inject(Fault fault) {
  if (pending != fault) return false;
  pending = Fault::none;
  return true;
}
}  // namespace

extern "C" {
ssize_t __real_pread(int, void*, size_t, off_t);
ssize_t __wrap_pread(int fd, void* data, size_t size, off_t offset) {
  if (fd == target) {
    if (inject(Fault::permanent)) {
      errno = EIO;
      return -1;
    }
    if (inject(Fault::interrupt)) {
      errno = EINTR;
      return -1;
    }
    if (inject(Fault::short_read)) size = 7;
    if (offset && inject(Fault::early_eof)) return 0;
  }
  return __real_pread(fd, data, size, offset);
}

int __real_dup(int);
int __wrap_dup(int fd) {
  if (inject(Fault::duplicate_fd)) {
    errno = EMFILE;
    return -1;
  }
  return __real_dup(fd);
}

// All fcntl calls in the standalone capture backend take an integer argument.
int __real_fcntl(int, int, ...);
int __wrap_fcntl(int fd, int command, ...) {
  if (command == F_SETFD && inject(Fault::set_flags)) {
    errno = EIO;
    return -1;
  }
  va_list args;
  va_start(args, command);
  int value = va_arg(args, int);
  va_end(args);
  return __real_fcntl(fd, command, value);
}

int __real_fstat(int, struct stat*);
int __wrap_fstat(int fd, struct stat* info) {
  if (fd == target && inject(Fault::stat_error)) {
    errno = EIO;
    return -1;
  }
  int status = __real_fstat(fd, info);
  if (fd == target && inject(Fault::short_size)) info->st_size = 1;
  return status;
}

FILE* __real_fdopen(int, const char*);
FILE* __wrap_fdopen(int fd, const char* mode) {
  if (inject(Fault::stream)) {
    errno = EMFILE;
    return nullptr;
  }
  return __real_fdopen(fd, mode);
}
}

int main() {
  using namespace annotest_platform;
  auto count = [] {
    return std::distance(std::filesystem::directory_iterator("/proc/self/fd"),
                         std::filesystem::directory_iterator{});
  };
  auto before = count();
  for (auto fault : {Fault::duplicate_fd, Fault::set_flags}) {
    pending = fault;
    if (save_console(STDOUT_FILENO) != -1 || pending != Fault::none || count() != before) return 11;
  }
  pending = Fault::stream;
  FILE* file = temporary_file();
  if (!file) return 1;
  // On kernels without memfd support, temporary_file uses tmpfile directly.
  target = fileno(file);
  if (captured_size(file) != 0) return 2;
  pending = Fault::stat_error;
  if (captured_size(file) != -1 || pending != Fault::none) return 3;
  std::fclose(file);
  if (count() != before) return 4;

  for (int length : {0, 1, 4095, 4096, 4097, 12345}) {
    target = open_capture();
    if (target < 0) return 5;
    std::string data;
    for (int i = 0; i < length; ++i) data += static_cast<char>(i % 251);
    if (write(target, data.data(), data.size()) != length) return 6;
    if (lseek(target, 3, SEEK_SET) != 3) return 7;
    pending = Fault::permanent;
    if (!read_capture(target).empty() || pending != Fault::none) return 12;
    for (auto fault : {Fault::none, Fault::interrupt, Fault::short_read, Fault::stat_error,
                       Fault::short_size, Fault::early_eof}) {
      if (length < 4096 && (fault == Fault::stat_error || fault == Fault::short_size)) continue;
      if (length <= 4096 && fault == Fault::early_eof) continue;
      pending = fault;
      if (read_capture(target) != data || pending != Fault::none) {
        std::fprintf(stderr, "Capture mismatch at length %d, fault %d\n", length, int(fault));
        return 8;
      }
      if (lseek(target, 0, SEEK_CUR) != 3) return 9;
    }
    close_descriptor(target);
  }
  return count() == before ? 0 : 10;
}
