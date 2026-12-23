export enum class test_status { passed, failed, skipped };
export struct failure_result {
  failure_types type;
  std::string message, phase;
  std::optional<std::pair<std::string, std::size_t>> location;
};
inline thread_local std::vector<failure_result>* intercepted_failures = nullptr;
inline std::vector<failure_result>* all_thread_interception = nullptr;
inline std::mutex interception_mutex;
inline bool break_on_failure = false;
void debugger_break();
export struct test_result {
  std::string suite, name;
  test_status status = test_status::passed;
  double seconds = 0;
  std::string skip_reason;
  std::size_t failures = 0;
  std::vector<failure_result> details;
  std::vector<std::pair<std::string, std::string>> properties;
  std::string standard_output, standard_error;
  std::string file, parameters;
  std::size_t line = 0;
  std::vector<std::string> tags;
};
export struct assertion_event {
  std::string message, phase;
  std::optional<std::pair<std::string, std::size_t>> location;
};
export struct test_info {
  std::string suite, name, file, parameters;
  std::size_t line = 0;
  std::vector<std::string> tags;
  bool disabled = false;
};
export struct suite_result {
  std::string name;
  unsigned tests = 0, failed = 0, skipped = 0, errors = 0;
  double seconds = 0;
};
export struct test_listener {
  virtual ~test_listener() = default;
  virtual void on_discovery(std::string_view, std::string_view) {}
  virtual void on_test_discovered(const test_info&) {}
  virtual void on_suite_result(const suite_result&) {}
  virtual void on_suite_start(std::string_view) {}
  virtual void on_suite_end(std::string_view) {}
  virtual void on_test_start(std::string_view, std::string_view) {}
  virtual void on_assertion(const assertion_event&) {}
  virtual void on_test_end(const test_result&) {}
  virtual void on_run_end(std::span<const test_result>) {}
  virtual void before_test() {}
  virtual void after_test() {}
};
inline std::vector<std::shared_ptr<test_listener>> listeners;
inline std::unordered_map<test_listener*, std::string> listener_scopes;
inline std::vector<std::shared_ptr<test_listener>> selected_listeners;
inline bool listener_selection_active = false;
inline std::string observer_suite;
struct observer_failure {
  std::string suite, phase, message;
};
inline std::vector<observer_failure> observer_failures;
export inline void add_listener(std::shared_ptr<test_listener> listener,
                                std::string suite_scope = {}) {
  if (!listener) throw std::invalid_argument("Null test listener");
  listener_scopes[listener.get()] = std::move(suite_scope);
  listeners.push_back(std::move(listener));
}
export inline void clear_listeners() {
  listeners.clear();
  listener_scopes.clear();
}
inline auto listener_snapshot() {
  return listener_selection_active ? selected_listeners : listeners;
}
inline void select_listeners(std::string_view suite) {
  observer_suite = suite;
  listener_selection_active = true;
  selected_listeners.clear();
  for (const auto& listener : listeners) {
    const auto& scope = listener_scopes[listener.get()];
    if (scope.empty() || suite == scope || suite.starts_with(scope + "."))
      selected_listeners.push_back(listener);
  }
}
inline std::recursive_mutex observer_mutex;
template <typename Callback>
void notify_listeners(std::string_view phase, Callback callback) {
  std::lock_guard lock(observer_mutex);
  for (const auto& listener : listener_snapshot()) {
    try {
      callback(*listener);
    } catch (const std::exception& error) {
      observer_failures.push_back({observer_suite, std::string(phase), error.what()});
    } catch (...) {
      observer_failures.push_back(
          {observer_suite, std::string(phase), "Unknown listener exception"});
    }
  }
}
