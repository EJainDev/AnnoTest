inline bool quiet_execution = false;
inline std::string current_phase;
inline thread_local std::vector<std::string> traces;
export class scoped_trace {
 public:
  explicit scoped_trace(std::string message,
                        std::source_location location = std::source_location::current()) {
    traces.push_back(std::format("{}:{}: {}", location.file_name(), location.line(), message));
  }
  scoped_trace(const scoped_trace&) = delete;
  scoped_trace& operator=(const scoped_trace&) = delete;
  ~scoped_trace() { traces.pop_back(); }
};
export using scoped_message = scoped_trace;

export class temporary_directory {
 public:
  temporary_directory() {
    auto base = std::filesystem::temp_directory_path();
    std::random_device random;
    for (int attempt = 0; attempt < 100; ++attempt) {
      directory_ = base / std::format("annotest-{:08x}-{:08x}", random(), random());
      if (std::filesystem::create_directory(directory_)) return;
    }
    throw std::runtime_error("Cannot create unique temporary directory");
  }
  temporary_directory(const temporary_directory&) = delete;
  temporary_directory& operator=(const temporary_directory&) = delete;
  ~temporary_directory() {
    std::error_code error;
    std::filesystem::remove_all(directory_, error);
  }
  const std::filesystem::path& path() const { return directory_; }

 private:
  std::filesystem::path directory_;
};
export class resource_scope {
  struct entry {
    std::string key;
    std::type_index type;
    std::shared_ptr<void> value;
  };
  std::vector<entry> entries;

 public:
  resource_scope() = default;
  resource_scope(const resource_scope&) = delete;
  resource_scope& operator=(const resource_scope&) = delete;
  ~resource_scope() { clear(); }
  void clear() {
    while (!entries.empty()) entries.pop_back();
  }
  template <typename T, typename Factory>
  std::shared_ptr<T> get_or_create(std::string key, Factory factory) {
    for (auto& entry : entries)
      if (entry.key == key) {
        if (entry.type != typeid(T)) throw std::logic_error("Resource key has a different type");
        return std::static_pointer_cast<T>(entry.value);
      }
    std::shared_ptr<T> value = std::invoke(factory);
    if (!value) throw std::invalid_argument("Null scoped resource");
    entries.push_back({std::move(key), typeid(T), value});
    return value;
  }
};
export struct test_context {
  std::string suite, name, parameters;
  std::vector<std::string> tags;
  unsigned repetition = 0;
  std::unique_ptr<temporary_directory> directory;
  resource_scope resources;
  const std::filesystem::path& temp_dir() {
    if (!directory) directory = std::make_unique<temporary_directory>();
    return directory->path();
  }
};
inline test_context* active_context = nullptr;
export inline test_context& current_test() {
  if (!active_context) throw std::logic_error("No active test");
  return *active_context;
}
export void record_property(std::string name, std::string value);

inline std::mutex failures_mtx;
