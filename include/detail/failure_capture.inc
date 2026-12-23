export inline std::vector<failure_result> current_failures() {
  std::lock_guard lock(failures_mtx);
  std::vector<failure_result> result;
  if (!suite_log.testcases.empty())
    for (const auto& failure : suite_log.testcases.back().failures)
      result.push_back({failure.type, failure.message, failure.phase, failure.cdata.location});
  return result;
}
inline std::size_t active_failure_count() {
  {
    std::lock_guard lock(interception_mutex);
    auto* captured = intercepted_failures ? intercepted_failures : all_thread_interception;
    if (captured) return captured->size();
  }
  std::lock_guard lock(failures_mtx);
  return suite_log.testcases.empty() ? 0 : suite_log.testcases.back().failures.size();
}
export inline bool has_failure() { return !current_failures().empty(); }
export inline bool has_fatal_failure() {
  return std::ranges::any_of(current_failures(),
                             [](const auto& f) { return f.type == failure_types::assertion; });
}
export inline bool has_nonfatal_failure() {
  return std::ranges::any_of(current_failures(),
                             [](const auto& f) { return f.type == failure_types::expectation; });
}
export template <typename F>
std::vector<failure_result> capture_failures(F&& callable, bool all_threads = false) {
  std::vector<failure_result> captured;
  auto* previous = intercepted_failures;
  if (all_threads) {
    std::lock_guard lock(interception_mutex);
    if (all_thread_interception)
      throw std::logic_error("An all-thread failure capture is already active");
    all_thread_interception = &captured;
  }
  intercepted_failures = &captured;
  struct guard {
    std::vector<failure_result>* previous;
    bool all_threads;
    ~guard() {
      std::lock_guard lock(interception_mutex);
      if (all_threads) all_thread_interception = nullptr;
      intercepted_failures = previous;
    }
  } restore{previous, all_threads};
  try {
    std::invoke(std::forward<F>(callable));
  } catch (const assertion_error&) {
  }
  return captured;
}
export inline std::jthread test_thread(std::function<void()> body) {
  return std::jthread([body = std::move(body)] {
    try {
      body();
    } catch (const assertion_error&) {
    } catch (const std::exception& error) {
      suite_log.add_failure(
          {failure_types::uncaught_exception, error.what(), {.message = error.what()}});
    } catch (...) {
      suite_log.add_failure({failure_types::unknown,
                             "Unknown helper-thread exception",
                             {.message = "Unknown helper-thread exception"}});
    }
  });
}
