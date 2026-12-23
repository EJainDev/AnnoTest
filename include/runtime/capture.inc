// Temporary files let large writes complete without full pipes or background reader threads.
class capture_file {
 public:
  capture_file() = default;
  capture_file(const capture_file&) = delete;
  capture_file& operator=(const capture_file&) = delete;
#ifdef _WIN32
  void open() { file = annotest_platform::temporary_file(); }
  ~capture_file() { if (file) std::fclose(file); }
  int fd() const { return file ? annotest_platform::descriptor(file) : -1; }
  std::string read() const {
    // Size the string once, even if the test repositioned the descriptor.
    auto size = annotest_platform::captured_size(file);
    if (size == 0) return {};
    std::rewind(file);
    std::string result;
    if (size > 0) {
      result.resize_and_overwrite(size, [&](char* data, std::size_t) {
        return std::fread(data, 1, size, file);
      });
    }
    char buffer[4096];
    while (auto n = std::fread(buffer, 1, sizeof(buffer), file)) result.append(buffer, n);
    return result;
  }
 private:
  std::FILE* file = nullptr;
#else
  void open() { handle = annotest_platform::open_capture(); }
  ~capture_file() { if (handle >= 0) annotest_platform::close_descriptor(handle); }
  int fd() const { return handle; }
  std::string read() const { return annotest_platform::read_capture(handle); }
 private:
  int handle = -1;
#endif
};

class std_streams {
 public:
  std_streams() {
    std::cout.flush();
    std::cerr.flush();
    std::fflush(nullptr);
    saved_handles = annotest_platform::save_standard_handles();
    out.open();
    err.open();
    saved_out = annotest_platform::save_console(1);
    saved_err = annotest_platform::save_console(2);
    if (out.fd() < 0 || err.fd() < 0 || saved_out < 0 || saved_err < 0) {
      restore();
      throw std::runtime_error("Cannot capture test output");
    }
    if (annotest_platform::redirect(out.fd(), 1) < 0 ||
        annotest_platform::redirect(err.fd(), 2) < 0) {
      restore();
      throw std::runtime_error("Cannot redirect test output");
    }
    annotest_platform::sync_standard_handles();
  }
  std_streams(const std_streams&) = delete;
  std_streams& operator=(const std_streams&) = delete;
  ~std_streams() {
    std::cout.flush();
    std::cerr.flush();
    std::fflush(nullptr);
    suite_log.testcases.back().sysout = out.read();
    suite_log.testcases.back().syserr = err.read();
    restore();
  }

 private:
  void restore() {
    if (saved_out >= 0) {
      annotest_platform::redirect(saved_out, 1);
      annotest_platform::release_console(saved_out, 1);
      saved_out = -1;
    }
    if (saved_err >= 0) {
      annotest_platform::redirect(saved_err, 2);
      annotest_platform::release_console(saved_err, 2);
      saved_err = -1;
    }
    annotest_platform::restore_standard_handles(saved_handles);
  }
  capture_file out, err;
  int saved_out = -1;
  int saved_err = -1;
  annotest_platform::standard_handles saved_handles{};
};
