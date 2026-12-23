std::string xml_path(const std::filesystem::path& path) {
  const auto bytes = path.u8string();
  return xml_text(std::string(bytes.begin(), bytes.end()));
}

struct[[= xml::name{"testsuite"}]] suite_xml_log {
  [[= xml::attribute]] std::string name;
  [[ = xml::attribute, = xml::format{xml_path} ]] std::filesystem::path file;
  [[ = xml::attribute, = xml::name{"tests"} ]] unsigned int total_tests;
  [[ = xml::attribute, = xml::name{"failures"} ]] unsigned int failed = 0;
  [[= xml::attribute]] unsigned int skipped = 0;
  [[= xml::attribute]] unsigned int errors = 0;
  [[= xml::attribute]] double time = 0.0;
  [[= xml::attribute]] std::string timestamp;

  [[ = xml::raw, = xml::iter{"testcase", "testcases"},
     = xml::exclude_on_empty ]] std::vector<test_xml_log>
      testcases;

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
