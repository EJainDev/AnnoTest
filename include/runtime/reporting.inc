std::string json_quote(std::string_view text) {
  std::string result = "\"";
  result.reserve(text.size() + 2);
  if (std::ranges::all_of(text, [](unsigned char c) {
        return c >= 32 && c < 128 && c != '"' && c != '\\';
      })) {
    result += text;
    result += '"';
    return result;
  }
  for (unsigned char c : xml_text(text)) {
    if (c == '"' || c == '\\') {
      result += '\\';
      result += c;
    } else if (c < 0x20)
      result += std::format("\\u{:04x}", c);
    else
      result += c;
  }
  return result + "\"";
}
std::string json_strings(std::span<const std::string> values) {
  std::string result = "[";
  for (const auto& value : values) {
    if (result.size() > 1) result += ',';
    result += json_quote(value);
  }
  return result + ']';
}

void write_report(const std::string& path, std::string_view contents) {
  std::ofstream output(std::filesystem::path(std::u8string(path.begin(), path.end())));
  output << contents;
  output.flush();
  if (!output) throw std::runtime_error("Cannot write report file");
}

void print_summary(const std::vector<suite_xml_log>& reports) {
  unsigned tests = 0, failures = 0, skipped = 0;
  for (const auto& report : reports) {
    tests += report.total_tests;
    failures += report.failed;
    skipped += report.skipped;
  }
  std::println("Tests: {}, failures: {}, skipped: {}", tests, failures, skipped);
}

int finish_run(const runner_options& options, std::vector<test_result>& results,
               std::vector<suite_xml_log>& reports, int status,
               const std::unordered_map<std::string, const execution_case*>& result_metadata) {
  // Index repeated results in execution order. Suite teardown may append output
  // after on_test_end, so refresh the snapshots passed to the final reporters.
  std::unordered_map<std::string, std::vector<std::size_t>> result_indices;
  if (!listeners.empty()) {
    for (std::size_t i = results.size(); i-- > 0;)
      result_indices[results[i].suite + "." + results[i].name].push_back(i);
    for (const auto& report : reports) {
      for (const auto& entry : report.testcases) {
        auto found = result_indices.find(report.name + "." + entry.name);
        if (found == result_indices.end() || found->second.empty()) continue;
        auto& result = results[found->second.back()];
        found->second.pop_back();
        result.standard_output = entry.sysout;
        result.standard_error = entry.syserr;
      }
    }
  }
  // Each registration receives final results once, regardless of its suite scope.
  for (const auto& registration : listeners) {
    selected_listeners = {registration};
    const auto& scope = listener_scopes[registration.get()];
    if (scope.empty()) {
      notify_listeners("on_run_end",
                       [&](test_listener& listener) { listener.on_run_end(results); });
      continue;
    }
    std::vector<test_result> scoped_results;
    for (const auto& result : results)
      if (scope.empty() || result.suite == scope || result.suite.starts_with(scope + "."))
        scoped_results.push_back(result);
    notify_listeners("on_run_end",
                     [&](test_listener& listener) { listener.on_run_end(scoped_results); });
  }
  for (const auto& report : reports) {
    select_listeners(report.name);
    suite_result summary{.name = report.name,
                         .tests = static_cast<unsigned>(report.testcases.size()),
                         .seconds = report.time};
    for (const auto& entry : report.testcases) {
      summary.failed += entry.failed;
      summary.skipped += !entry.skip_entries.empty();
      summary.errors += entry.errors;
    }
    notify_listeners("on_suite_result",
                     [&](test_listener& listener) { listener.on_suite_result(summary); });
  }
  for (const auto& error : observer_failures) {
    auto found = std::ranges::find_if(
        reports, [&](const auto& report) { return report.name == error.suite; });
    if (found == reports.end()) found = reports.begin();
    if (found == reports.end()) continue;
    test_xml_log entry{
        .test_class = found->name, .name = "_listener." + error.phase, .failed = true, .errors = 1};
    entry.failures.push_back({failure_types::uncaught_exception,
                              error.message,
                              {.message = error.message, .stacktrace = std::nullopt},
                              error.phase});
    found->testcases.push_back(std::move(entry));
    status = 1;
  }
  for (auto& report : reports) {
    report.total_tests = report.testcases.size();
    report.failed = report.errors = report.skipped = 0;
    for (const auto& entry : report.testcases) {
      report.failed += entry.failed;
      report.errors += entry.errors;
      report.skipped += !entry.skip_entries.empty();
    }
  }
  if (options.worker) {
    for (const auto& report : reports)
      if (!report.testcases.empty()) {
        auto entry = report.testcases.front();
        for (std::size_t i = 1; i < report.testcases.size(); ++i) {
          const auto& extra = report.testcases[i];
          entry.failures.insert(entry.failures.end(), extra.failures.begin(), extra.failures.end());
          entry.failed |= extra.failed;
        }
        if (entry.failed) entry.skip_entries.clear();
        write_worker(options.worker_result, entry);
        break;
      }
  }
  if (!options.json_output.empty()) {
    try {
      auto quote = json_quote;
      unsigned total = 0, failed = 0, skipped = 0;
      for (const auto& report : reports) {
        total += report.total_tests;
        failed += report.failed;
        skipped += report.skipped;
      }
      std::string json = std::format(
          "{{\"schema_version\":1,\"tests\":{},\"failed\":{},\"skipped\":{},\"suites\":[", total,
          failed, skipped);
      bool first_suite = true;
      for (const auto& report : reports) {
        if (!std::exchange(first_suite, false)) json += ',';
        json += "{\"name\":" + quote(report.name) + ",\"file\":" + quote(report.file.string()) +
                ",\"time\":" + std::to_string(report.time) + ",\"tests\":[";
        bool first_test = true;
        for (const auto& entry : report.testcases) {
          if (!std::exchange(first_test, false)) json += ',';
          json += "{\"name\":" + quote(entry.name) + ",\"file\":" + quote(entry.file) +
                  ",\"line\":" + std::to_string(entry.line) + ",\"status\":" +
                  quote(entry.failed ? "failed"
                                     : (!entry.skip_entries.empty() ? "skipped" : "passed")) +
                  ",\"time\":" + std::to_string(entry.time) + ",\"stdout\":" + quote(entry.sysout) +
                  ",\"stderr\":" + quote(entry.syserr);
          auto found = result_metadata.empty() ? result_metadata.end()
                                               : result_metadata.find(report.name + "." + entry.name);
          auto* metadata = found == result_metadata.end() ? nullptr : found->second;
          json += ",\"parameters\":" + quote(metadata ? metadata->parameters : "") +
                  ",\"tags\":" + (metadata ? json_strings(metadata->tags) : "[]") +
                  ",\"failures\":[";
          bool first_failure = true;
          for (const auto& failure : entry.failures) {
            if (!std::exchange(first_failure, false)) json += ',';
            json +=
                "{\"message\":" + quote(failure.message) + ",\"phase\":" + quote(failure.phase) +
                ",\"type\":" + quote(std::format("{}", failure.type)) +
                ",\"diagnostic\":" + quote(std::format("{}", failure.cdata)) + ",\"location\":" +
                (failure.cdata.location
                     ? "{\"file\":" + quote(failure.cdata.location->first) +
                           ",\"line\":" + std::to_string(failure.cdata.location->second) + "}"
                     : "null") +
                "}";
          }
          json += "],\"skip_reason\":" +
                  quote(entry.skip_entries.empty() ? "" : entry.skip_entries.front().message) +
                  ",\"properties\":[";
          bool first_property = true;
          for (const auto& property : entry.properties) {
            if (!std::exchange(first_property, false)) json += ',';
            json +=
                "{\"name\":" + quote(property.name) + ",\"value\":" + quote(property.value) + "}";
          }
          json += "]}";
        }
        json += "]}";
      }
      json += "]}\n";
      write_report(options.json_output, json);
    } catch (const std::exception& error) {
      std::println(std::cerr, "Cannot write JSON report {}: {}", options.json_output, error.what());
      status = 1;
    }
  }
  if (!options.xml_output.empty()) {
    try {
      std::string contents;
      if (reports.size() != 1) {
        unsigned tests = 0, failures = 0, skips = 0, errors = 0;
        double time = 0;
        for (const auto& report : reports) {
          tests += report.total_tests;
          failures += report.failed;
          skips += report.skipped;
          errors += report.errors;
          time += report.time;
        }
        contents = std::format(
            "<testsuites tests=\"{}\" failures=\"{}\" skipped=\"{}\" errors=\"{}\" time=\"{}\">",
            tests, failures, skips, errors, time);
      }
      for (auto& report : reports) {
        auto xml = xml_report(report);
        if (xml.starts_with("<?xml")) xml.erase(0, xml.find("?>") + 2);
        if (reports.size() == 1)
          contents = std::move(xml);
        else
          contents += xml;
      }
      if (reports.size() != 1) contents += "</testsuites>";
      write_report(options.xml_output, contents);
    } catch (const std::exception& error) {
      std::println(std::cerr, "Cannot write XML report {}: {}", options.xml_output, error.what());
      status = 1;
    }
  }
  if (options.brief) print_summary(reports);
  return status;
}
