std::string read_bytes(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(input), {}};
}
void put_string(std::ostream& stream, const std::string& value) {
  std::uint64_t size = value.size();
  stream.write(reinterpret_cast<const char*>(&size), sizeof(size));
  stream.write(value.data(), value.size());
}
std::string get_string(std::istream& stream) {
  std::uint64_t size = 0;
  stream.read(reinterpret_cast<char*>(&size), sizeof(size));
  if (!stream || size > 64 * 1024 * 1024) throw std::runtime_error("Invalid worker result");
  std::string value(size, '\0');
  stream.read(value.data(), value.size());
  if (!stream) throw std::runtime_error("Incomplete worker result");
  return value;
}
void write_worker(const std::string& path, const test_xml_log& test) {
  std::ofstream stream(std::filesystem::path(std::u8string(path.begin(), path.end())),
                       std::ios::binary);
  put_string(stream, "AnnoTest worker 2");
  put_string(stream, std::to_string(test.time));
  put_string(stream, test.sysout);
  put_string(stream, test.syserr);
  put_string(stream, test.skip_entries.empty() ? "0" : "1");
  put_string(stream, test.skip_entries.empty() ? "" : test.skip_entries.front().message);
  put_string(stream, std::to_string(test.failures.size()));
  for (const auto& failure : test.failures) {
    put_string(stream, std::to_string(static_cast<int>(failure.type)));
    put_string(stream, failure.message);
    put_string(stream, failure.phase);
    put_string(stream, failure.cdata.message);
    put_string(stream, failure.cdata.location ? "1" : "0");
    if (failure.cdata.location) {
      put_string(stream, failure.cdata.location->first);
      put_string(stream, std::to_string(failure.cdata.location->second));
    }
    bool has_trace =
        failure.cdata.decoded_stacktrace.has_value() || failure.cdata.stacktrace.has_value();
    put_string(stream, has_trace ? "1" : "0");
    if (has_trace)
      put_string(stream, failure.cdata.decoded_stacktrace
                             ? *failure.cdata.decoded_stacktrace
                             : std::format("{}", *failure.cdata.stacktrace));
  }
  put_string(stream, std::to_string(test.properties.size()));
  for (const auto& property : test.properties) {
    put_string(stream, property.name);
    put_string(stream, property.value);
  }
  stream.flush();
  if (!stream) throw std::runtime_error("Cannot write worker result");
}
test_xml_log read_worker(const std::filesystem::path& path, std::string suite, std::string name) {
  std::ifstream stream(path, std::ios::binary);
  if (get_string(stream) != "AnnoTest worker 2")
    throw std::runtime_error("Invalid worker protocol");
  test_xml_log test{.test_class = std::move(suite), .name = std::move(name)};
  test.time = std::stod(get_string(stream));
  test.sysout = get_string(stream);
  test.syserr = get_string(stream);
  bool is_skipped = get_string(stream) == "1";
  auto skipped = get_string(stream);
  if (is_skipped) test.skip_entries.push_back({skipped});
  auto count = std::stoul(get_string(stream));
  if (count > 100000) throw std::runtime_error("Invalid worker failure count");
  for (unsigned i = 0; i < count; ++i) {
    auto kind = std::stoi(get_string(stream));
    if (kind < 0 || kind > static_cast<int>(failure_types::unknown))
      throw std::runtime_error("Invalid worker failure type");
    auto message = get_string(stream), phase = get_string(stream), detail = get_string(stream);
    failure_cdata data{.message = detail, .stacktrace = std::nullopt};
    if (get_string(stream) == "1") {
      auto file = get_string(stream);
      auto line = std::stoull(get_string(stream));
      data.location = std::pair{std::move(file), static_cast<std::size_t>(line)};
    }
    if (get_string(stream) == "1") data.decoded_stacktrace = get_string(stream);
    test.failures.push_back({static_cast<failure_types>(kind), message, std::move(data), phase});
  }
  count = std::stoul(get_string(stream));
  if (count > 100000) throw std::runtime_error("Invalid worker property count");
  for (unsigned i = 0; i < count; ++i) {
    auto key = get_string(stream), value = get_string(stream);
    test.properties.push_back({std::move(key), std::move(value)});
  }
  test.failed = !test.failures.empty();
  for (const auto& failure : test.failures)
    if (failure.type == failure_types::uncaught_exception ||
        failure.type == failure_types::unknown || failure.type == failure_types::contract_violation)
      ++test.errors;
  return test;
}

test_xml_log run_isolated(execution_suite& suite, execution_case& test, unsigned repetition,
                          const runner_options& options, int argc, char** argv) {
  temporary_directory scratch;
  auto dir = scratch.path();
  auto bytes = [](const std::filesystem::path& path) {
    auto u = path.u8string();
    return std::string(u.begin(), u.end());
  };
  auto result_path = dir / "result.bin";
  std::vector<std::string> args{argc > 0 && argv && argv[0] ? argv[0] : "",
                                "--test-name=" + suite.name + "." + test.name,
                                "--worker-result=" + bytes(result_path), "--run-disabled",
                                "--worker-repetition=" + std::to_string(repetition)};
  auto deadline = options.timeout_seconds > 0 ? options.timeout_seconds : test.timeout_seconds;
  auto start = std::chrono::steady_clock::now();
  auto child =
      annotest_platform::run_process(args, bytes(dir / "stdout"), bytes(dir / "stderr"), deadline);
  test_xml_log entry{.test_class = suite.name, .name = test.name};
  try {
    if (child.timed_out || !child.detail.empty() || child.exit_code < 0 || child.exit_code > 1)
      throw std::runtime_error(child.detail.empty() ? "Test worker crashed" : child.detail);
    entry = read_worker(result_path, suite.name, test.name);
    if (child.exit_code != static_cast<int>(entry.failed))
      throw std::runtime_error("Worker exit status disagrees with result");
  } catch (const std::exception& error) {
    // A rejected worker result is untrusted, including any partially decoded failures.
    entry = test_xml_log{.test_class = suite.name, .name = test.name};
    entry.failed = true;
    entry.errors = 1;
    entry.time = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    entry.sysout = read_bytes(dir / "stdout");
    entry.syserr = read_bytes(dir / "stderr");
    entry.failures.push_back({failure_types::uncaught_exception,
                              error.what(),
                              {.message = error.what(), .stacktrace = std::nullopt},
                              child.timed_out ? "timeout" : "process"});
  }
  return entry;
}
