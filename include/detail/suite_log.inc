struct suite_xml_log {
  std::string name;
  std::filesystem::path file;
  unsigned int total_tests;
  unsigned int failed = 0;
  unsigned int skipped = 0;
  unsigned int errors = 0;
  double time = 0.0;
  std::string timestamp;

  std::vector<test_xml_log> testcases;

  void add_failure(failure_xml_log failure) {
    failure.phase = current_phase;
    for (const auto& trace : traces) {
      failure.message += "\nTrace: " + trace;
      failure.cdata.message += "\nTrace: " + trace;
    }
    {
      std::lock_guard lock(interception_mutex);
      auto* target = intercepted_failures ? intercepted_failures : all_thread_interception;
      if (target) {
        target->push_back({failure.type, failure.message, failure.phase, failure.cdata.location});
        return;
      }
    }
    if (break_on_failure) debugger_break();
    {
      std::lock_guard lock(failures_mtx);
      if (testcases.empty()) return;
      if (listener_selection_active && selected_listeners.empty()) {
        testcases.back().failures.emplace_back(std::move(failure));
        return;
      }
      testcases.back().failures.emplace_back(failure);
    }
    static thread_local bool notifying = false;
    if (notifying) return;
    notifying = true;
    struct guard {
      bool& flag;
      ~guard() { flag = false; }
    } cleanup{notifying};
    notify_listeners("on_assertion", [&](test_listener& listener) {
      listener.on_assertion({failure.message, failure.phase, failure.cdata.location});
    });
  }

  void reset() {
    std::lock_guard lock(failures_mtx);
    name.clear();
    file.clear();
    total_tests = failed = skipped = errors = 0;
    time = 0;
    timestamp.clear();
    testcases.clear();
  }
};

inline suite_xml_log suite_log;
