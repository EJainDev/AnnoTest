int list_tests(std::vector<execution_suite>& suites, const runner_options& options) {
  if (options.list_json) {
    std::string json = "{\"schema_version\":1,\"suites\":[";
    bool first_suite = true;
    for (const auto& suite : suites) {
      if (!std::exchange(first_suite, false)) json += ',';
      json += "{\"name\":" + json_quote(suite.name) + ",\"file\":" + json_quote(suite.file) +
              ",\"tests\":[";
      bool first_test = true;
      for (const auto& test : suite.cases) {
        if (!std::exchange(first_test, false)) json += ',';
        json += "{\"name\":" + json_quote(test.name) +
                ",\"full_name\":" + json_quote(suite.name + "." + test.name) +
                ",\"base_name\":" + json_quote(suite.name + "." + test.base_name) +
                ",\"file\":" + json_quote(test.file) + ",\"line\":" + std::to_string(test.line) +
                ",\"parameters\":" + json_quote(test.parameters) +
                ",\"tags\":" + json_strings(test.tags) +
                ",\"disabled\":" + (test.disabled ? "true" : "false") +
                ",\"skip_reason\":" + json_quote(test.skip_reason) + "}";
      }
      json += "]}";
    }
    std::println("{}", json + "]}");
  } else {
    for (const auto& suite : suites) {
      std::println("{}.", suite.name);
      for (const auto& test : suite.cases) std::println("\t{}", test.name);
    }
  }
  bool failed = false;
  for (std::size_t index = suites.size(); index-- > 0;) {
    auto& suite = suites[index];
    select_listeners(suite.name);
    suite_log.reset();
    suite_log.name = suite.name;
    std::unordered_set<std::string> finished;
    for (auto& test : suite.cases) {
      failed |= test.discovery_failed;
      if (test.finish_group && finished.insert(test.group_name).second)
        execute_cleanup(test.group_name, test.finish_group);
    }
    if (suite.finish_fixture) execute_cleanup("_fixture_teardown", suite.finish_fixture);
    for (const auto& entry : suite_log.testcases) failed |= entry.failed;
  }
  failed |= !observer_failures.empty();
  if (failed) std::println(std::cerr, "Cannot discover dynamic test factory");
  return failed ? 1 : 0;
}
