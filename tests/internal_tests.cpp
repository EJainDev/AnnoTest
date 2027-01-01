// Test private implementation behavior without exporting private exceptions or logs.
module annotest;
import std;

using namespace annotest;

// Verify constant evaluation across signed and unsigned conversion limits.
static_assert(annotest::to_string(0) == "0");
static_assert(annotest::to_string(42) == "42");
static_assert(annotest::to_string(-42) == "-42");
static_assert(annotest::to_string(std::numeric_limits<std::int64_t>::min()) ==
              "-9223372036854775808");
static_assert(annotest::to_string(std::numeric_limits<std::int64_t>::max()) ==
              "9223372036854775807");
static_assert(annotest::to_string(0u) == "0");
static_assert(annotest::to_string(42u) == "42");
static_assert(annotest::to_string(std::numeric_limits<std::uint64_t>::max()) ==
              "18446744073709551615");

void require(bool result, std::source_location where = std::source_location::current()) {
  if (!result) throw std::runtime_error(std::format("internal invariant failed at line {}", where.line()));
}

struct BasicDiscoveryParent {
  [[= before_each{}]] void parent_before() {}
  [[= after_each{}]] void parent_after() {}
  [[= test{}]] void inherited() {}
};
struct BasicDiscovery : BasicDiscoveryParent {
  [[= before_each{}]] void before(test_context&) {}
  [[= after_each{}]] void after(int = 0) {}
  [[= test{}]] void inherited() {}
  [[= test{}]] void first(int = 0) {}
  [[= test{.disabled = true, .repetitions = 3}]] void second(test_context&) {}
  [[= test{}]] static void third() {}
};
static_assert(basic_annotations<^^BasicDiscovery>.has_value());
static_assert([] {
  constexpr auto basic = get_tests<^^BasicDiscovery>();
  constexpr auto extended = get_extended_tests<^^BasicDiscovery>();
  if (std::string_view(basic.suite.name) != extended.suite.name ||
      basic.suite.suite != extended.suite.suite || basic.tests.size() != 4 ||
      basic.tests.size() != extended.tests.size() ||
      basic.suite.has_before_each != extended.suite.has_before_each ||
      basic.suite.has_after_each != extended.suite.has_after_each ||
      basic.suite.before_each != extended.suite.before_each ||
      basic.suite.after_each != extended.suite.after_each) return false;
  if (!std::ranges::equal(std::span{basic.suite.before_hooks.data, basic.suite.before_hooks.size},
                          std::span{extended.suite.before_hooks.data, extended.suite.before_hooks.size}) ||
      !std::ranges::equal(std::span{basic.suite.after_hooks.data, basic.suite.after_hooks.size},
                          std::span{extended.suite.after_hooks.data, extended.suite.after_hooks.size}))
    return false;
  for (std::size_t index = 0; index < basic.tests.size(); ++index) {
    const auto& first = basic.tests[index];
    const auto& second = extended.tests[index];
    if (first.test != second.test || first.raw_test != second.raw_test ||
        std::string_view(first.name) != second.name || first.disabled != second.disabled ||
        first.repetitions != second.repetitions || first.parameterized != second.parameterized ||
        first.runtime_parameters != second.runtime_parameters || first.dynamic != second.dynamic ||
        first.timeout_seconds != second.timeout_seconds || first.tags.size != second.tags.size)
      return false;
  }
  return true;
}());

constexpr auto integer_case = parameterize_pair<template_params<int>, parameters<int>>{parameters(7)};
struct IndexedCases {
  [[ = test{}, = parameterize{parameters(7)} ]] void value(int) {}
  template <typename T = int>
  [[ = test{}, = parameterize_dual{integer_case} ]] void dual(T) {}
};

void check_parameter_bounds() {
  static constexpr auto discovery = get_tests<^^IndexedCases>();
  fixture_state<IndexedCases> fixture;
  suite_log.reset();
  static constexpr auto indices = std::make_index_sequence<2>{};
  template for (constexpr auto index : indices) {
    static constexpr auto entry = discovery.tests[index];
    require(parameter_description<entry>(0).contains("7"));
    for (int invalid : {-1, 1}) {
      require(parameter_description<entry>(invalid).empty());
      require(run_discovered_test<discovery.suite, entry, IndexedCases>(&fixture, invalid) == 0);
      require(!fixture.value && suite_log.testcases.empty());
    }
  }
}

struct Hooked {
  static inline std::string order;
  [[= before_all{}]] static void setup() { order += "A"; }
  [[= test{}]] void reflected() { order += "B"; }
  [[= after_all{}]] static void cleanup() { order += "G"; }
};
struct OtherHook {
  [[= before_all{}]] static void setup() { Hooked::order += "D"; }
  [[= after_all{}]] static void cleanup() { Hooked::order += "F"; }
};

void check_mixed_registration() {
  register_test<Hooked>("Hooked", "same", [] { return std::make_unique<Hooked>(); },
                        [](Hooked&) { Hooked::order += "C"; });
  register_test<OtherHook>("Hooked", "other", [] { return std::make_unique<OtherHook>(); },
                           [](OtherHook&) { Hooked::order += "E"; });
  require(run_tests<Hooked>(0, nullptr) == 0);
  require(Hooked::order == "ABCDEFG");
}

struct Snapshot : test_listener, std::enable_shared_from_this<Snapshot> {
  std::vector<test_result> results;
  void on_run_end(std::span<const test_result> entries) override {
    results.assign(entries.begin(), entries.end());
  }
};

void check_cleanup_output() {
  auto snapshot = std::make_shared<Snapshot>();
  add_listener(snapshot);
  auto scoped = std::make_shared<Snapshot>();
  add_listener(scoped, "Parent");
  auto exact = std::make_shared<Snapshot>();
  add_listener(exact, "Sibling");
  register_test("Parent.Child", "first", [] {});
  register_test("Parent.Child", "second", [] {});
  register_test("Sibling", "unrelated", [] {});
  std::vector<execution_suite> suites{{.name = "Parent", .finish_fixture = [] {
                                       std::cout << "parent";
                                     }},
                                    {.name = "Parent.Empty"}};
  append_registered_tests(suites);
  for (auto& entry : suites[2].cases) {
    entry.group_name = "group";
    entry.finish_group = [] { std::cerr << "group"; };
  }
  require(run_plan(std::move(suites), {}, 0, nullptr) == 0);
  const auto& results = snapshot->results;
  require(results.size() == 3);
  require(results[0].standard_error.empty() && results[0].standard_output.empty());
  require(results[1].name == "second" && results[1].standard_error == "group" &&
          results[1].standard_output == "parent");
  require(results[2].standard_error.empty() && results[2].standard_output.empty());
  require(scoped->results.size() == 2 && scoped->results.back().standard_output == "parent");
  require(exact->results.size() == 1 && exact->results[0].name == "unrelated");
}

struct Generated {
  static inline int created, destroyed;
  Generated() { ++created; }
  ~Generated() { ++destroyed; }
  [[ = test{}, = test_factory{} ]] std::vector<dynamic_case> rows() {
    return std::vector<dynamic_case>{{"a", [] {}}, {"b", [] {}}};
  }
  [[ = test{}, = disallows_os{operating_system::windows, operating_system::linux_os,
                               operating_system::macos, operating_system::unknown},
     = test_factory{} ]] std::vector<dynamic_case> unavailable() {
    throw std::logic_error("unavailable factory called");
  }
};

void check_factory_lifetime() {
  std::vector<execution_suite> suites;
  append_root<Generated>(suites);
  auto& cases = suites.front().cases;
  auto children = cases[0].expand();
  require(children.size() == 2 && Generated::created == 1 && !Generated::destroyed);
  for (auto& child : children) child.finish_group();
  require(Generated::destroyed == 1);
  auto unavailable = cases[1].expand();
  require(unavailable.size() == 1 && !unavailable.front().discovery_failed);
  unavailable.front().finish_group();
  require(Generated::created == 1);
}

struct CleanupBase {
  static inline std::string events;
  [[= after_each{}]] void base() { events += 'B'; }
  ~CleanupBase() { events += 'D'; }
};
struct CleanupDerived : CleanupBase {
  [[= after_each{}]] void derived() { events += 'A'; }
};
struct CleanupLeaf : CleanupDerived {
  [[= after_each{}]] void leaf() { events += 'L'; }
};

template <typename T>
void check_retention(std::string hooks) {
  static constexpr auto suite = get_tests<^^T>().suite;
  CleanupBase::events.clear();
  fixture_state<T> fixture;
  fixture.retain = true;
  fixture.value = std::make_unique<T>();
  auto* original = fixture.value.get();
  end_fixture<suite>(fixture);
  require(fixture.value.get() == original && CleanupBase::events == hooks);
  end_fixture<suite>(fixture, true);
  require(!fixture.value && CleanupBase::events == hooks + hooks + "D");
  fixture.retain = false;
  CleanupBase::events.clear();
  fixture.value = std::make_unique<T>();
  end_fixture<suite>(fixture);
  require(!fixture.value && CleanupBase::events == hooks + "D");
}

void check_worker_failure() {
  temporary_directory directory;
  const auto path = directory.path() / "case.bin";
  const auto bytes = path.u8string();
  runner_options options{.worker = true, .worker_result = {bytes.begin(), bytes.end()},
                         .break_on_failure = true};
  register_test("Child", "one", [] { skip("initial skip"); });
  register_test("Child", "two", [] {
    suite_log.add_failure({failure_types::assertion, "forwarded",
                           {.message = "cause", .stacktrace = std::nullopt,
                            .decoded_stacktrace = "original frame"}});
  });
  // The worker can expand a factory even when the selector matches a later suite.
  execution_case filtered{.name = "unused", .base_name = "unused", .group_name = "source",
                          .finish_group = [] { std::cout << "unselected cleanup"; }};
  std::vector<execution_suite> suites{{.name = "Filtered", .cases = {filtered}}};
  options.test_names = {"Child.one", "Child.two"};
  append_registered_tests(suites);
  require(run_plan(std::move(suites), options, 0, nullptr) == 1);
  std::ifstream input(path, std::ios::binary);
  auto field = [&] {
    std::uint64_t size;
    require(bool(input.read(reinterpret_cast<char*>(&size), sizeof(size))) && size < 4096);
    std::string value(size, ' ');
    require(bool(input.read(value.data(), size)));
    return value;
  };
  require(field() == "AnnoTest worker 2");
  field();  // elapsed time
  require(field().empty());  // no output from the filtered suite
  field();  // stderr
  require(field() == "0" && field().empty() && field() == "1");
  require(field() == std::to_string(static_cast<int>(failure_types::assertion)));
  require(field() == "forwarded");
  field();  // phase
  require(field() == "cause" && field() == "0" && field() == "1" && field() == "original frame");
}

struct Conditional {
  static bool available() { return true; }
  static inline int calls;
  [[ = test{}, = enabled_if<&available>{} ]] void guarded() { ++calls; }
};

void check_late_properties(std::string key) {
  auto observer = std::make_shared<Snapshot>();
  execution_suite suite{.name = "Rows"};
  append_static_case(suite, {.name = "row", .base_name = "row"},
                     std::make_shared<std::string>(key),
                     [](void* data, int index) {
                       require(index == 0);
                       return execute_test(data, "row.1", [](void* data) {
                         record_property(*static_cast<std::string*>(data), "custom");
                       }, nullptr, nullptr);
                     }, 0, "(7)");
  append_static_case(suite, {.name = "observe", .base_name = "observe"}, observer,
                     [](void* data, int index) {
                       require(index == -1);
                       return execute_test(data, "observe", [](void* data) {
                         auto* target = static_cast<Snapshot*>(data);
                         add_listener(target->shared_from_this());
                       }, nullptr, nullptr);
                     });
  require(run_plan({suite}, {}, 0, nullptr) == 0);
  require(observer->results.size() == 2 && observer->results[1].name == "observe");
  const auto& row = observer->results.front();
  require(row.name == "row.1" && row.parameters == "(7)");
  const auto& fields = row.properties;
  require(fields.size() == (key == "parameters" ? 2 : 3));
  require(fields.front() == std::pair{key, std::string("custom")});
  if (key != "parameters") require(fields[1].first == "parameters" && fields[1].second == "(7)");
  require(fields.back().first == "repetition" && fields.back().second == "1");
}

void check_group_cleanup_failure() {
  int calls = 0;
  register_test("First", "one", [&] { ++calls; });
  register_test("Second", "two", [&] { ++calls; });
  std::vector<execution_suite> suites;
  append_registered_tests(suites);
  auto& first = suites.front().cases.front();
  first.group_name = "generated";
  first.finish_group = [] { throw std::runtime_error("cleanup failed"); };
  require(run_plan(suites, {.brief = true}, 0, nullptr) == 1);
  require(calls == 2);
}

extern "C++" int main(int argc, char** argv) {
  if (argc != 2) return 2;
  auto check_parameters = [](const auto& values) {
    require(print_parameters(values) == std::format("{}", values));
  };
  check_parameters(std::tuple{});
  check_parameters(std::tuple{true, false, -42, 42u});
  check_parameters(std::tuple{std::numeric_limits<std::int64_t>::min(),
                               std::numeric_limits<std::uint64_t>::max()});
  check_parameters(std::tuple{static_cast<signed char>(-7), static_cast<unsigned char>(9)});
  check_parameters(std::tuple{-0.0, 2.5f, 3.25L});
  check_parameters(std::tuple{std::numeric_limits<double>::infinity(),
                               std::numeric_limits<double>::quiet_NaN()});
  check_parameters(std::tuple{'\n', std::string("quoted \"text\"\n")});
  const std::string_view name = argv[1];
  if (name == "logger_without_test") {
    suite_log.reset();
    suite_log.add_failure({failure_types::expectation, "orphan", {.message = "orphan"}});
    require(suite_log.testcases.empty());
    require(current_failures().empty());
    test_context context;
    auto* saved_context = active_context;
    active_context = &context;
    bool rejected = false;
    try {
      record_property("orphan", "value");
    } catch (const std::logic_error& error) {
      rejected = std::string_view(error.what()) == "No active test";
    }
    active_context = saved_context;
    require(rejected);
  } else if (name == "unicode_string_boundaries") {
    const std::string expected = "\x7f\xc2\x80\xdf\xbf\xe0\xa0\x80\xef\xbf\xbf"
                                 "\xf0\x90\x80\x80\xf4\x8f\xbf\xbf";
    require(string_bytes<char32_t>(U"\x7f\u0080\u07ff\u0800\uffff\U00010000\U0010ffff") == expected);
    require(string_bytes<char16_t>(u"\x7f\u0080\u07ff\u0800\uffff\U00010000\U0010ffff") == expected);
    require(string_bytes<wchar_t>(L"\x7f\u0080\u07ff\u0800\uffff\U00010000\U0010ffff") == expected);
    const std::array<char32_t, 3> invalid{0xd800, 0xdfff, 0x110000};
    require(string_bytes<char32_t>({invalid.data(), invalid.size()}) ==
            "\\u{d800}\\u{dfff}\\u{110000}");
    require(string_bytes<char16_t>(u"\xd800x\xdfff") == "\\u{d800}x\\u{dfff}");
    require(string_bytes<char16_t>(u"\xd800") == "\\u{d800}");
    require(string_bytes<char16_t>(u"\xdbff\ue000") == "\\u{dbff}\xee\x80\x80");
    require(string_bytes<char32_t>(U"\ue000") == "\xee\x80\x80");
    const std::array<char32_t, 2> zero{0, 'A'};
    require(string_bytes<char32_t>({zero.data(), zero.size()}) == std::string("\0A", 2));
  } else if (name == "optional_failure_fields") {
    const failure_cdata data{
        .location = std::nullopt, .message = "plain", .stacktrace = std::nullopt};
    require(std::format("{}", data) == "Message: plain\n");
  } else if (name == "failure_type_formatting") {
    require(std::format("{}", failure_types::assertion) == "assertion");
    require(std::format("{}", failure_types::expectation) == "expectation");
    require(std::format("{}", failure_types::contract_violation) == "contract_violation");
    require(std::format("{}", failure_types::uncaught_exception) == "uncaught_exception");
    require(std::format("{}", failure_types::unknown) == "unknown");
    require(std::format("{}", static_cast<failure_types>(99)).empty());
  } else if (name == "xml_snapshot_preserves_raw_log") {
    suite_log.reset();
    auto saved = suite_log;
    suite_log.testcases.emplace_back();
    auto bytes = std::string("\x00\x80", 2);
    suite_log.name = bytes;
    suite_log.timestamp = bytes;
    const auto source_path = std::filesystem::path(u8"source-é中🙂\x01.cpp");
    suite_log.file = source_path;
    auto& entry = suite_log.testcases.back();
    entry.name = bytes;
    entry.test_class = bytes;
    entry.sysout = bytes;
    entry.syserr = bytes;
    entry.failures.push_back({failure_types::expectation,
                              bytes,
                              {.location = std::pair{std::string("path\x01"), std::size_t(7)},
                               .message = bytes,
                               .stacktrace = std::nullopt}});
    // The runner serializes a report snapshot, separate from the live suite log.
    auto report = suite_log;
    const auto serialized = xml_report(report);
    require(report.testcases.back().failures.back().cdata.sanitize_xml);
    const bool unchanged =
        suite_log.name == bytes && suite_log.timestamp == bytes && suite_log.file == source_path &&
        entry.name == bytes && entry.test_class == bytes && entry.sysout == bytes &&
        entry.syserr == bytes && entry.failures.back().message == bytes &&
        entry.failures.back().cdata.message == bytes && !entry.failures.back().cdata.sanitize_xml;
    suite_log = std::move(saved);
    require(unchanged);
    require(serialized.find("\\x00\\x80") != std::string::npos);
    require(serialized.find("source-é中🙂\\x01.cpp") != std::string::npos);
    require(serialized.find("Location: path\\x01:7") != std::string::npos);
  } else if (name == "unrecorded_assertion") {
    suite_log.reset();
    suite_log.name = "InternalTests";
    require(execute_test(
                nullptr, "unrecorded", [](void*) { throw assertion_error{"manual"}; }, nullptr,
                nullptr) == 1);
    require(suite_log.testcases.back().failures.size() == 1);
    require(suite_log.testcases.back().failures[0].message ==
            "Assertion failed with message \"manual\"");
  } else if (name == "grouped_assertion_outcomes") {
    std::function<void()> block;
    auto check = [&](int status, std::size_t failures, failure_types kind) {
      suite_log.reset();
      suite_log.name = "InternalTests";
      require(execute_test(
                  &block, "grouped", [](void* data) {
                    run_assertion_block(*static_cast<std::function<void()>*>(data));
                  }, nullptr, nullptr) == status);
      const auto& result = suite_log.testcases.back();
      require(result.failures.size() == failures);
      if (failures) require(result.failures[0].type == kind);
    };
    block = [] {};
    check(0, 0, failure_types::unknown);
    block = [] { assert_true(false); };
    check(1, 1, failure_types::assertion);
    block = [] { throw assertion_error{"manual group failure"}; };
    check(1, 1, failure_types::assertion);
    block = [] { throw std::runtime_error("group exception"); };
    check(1, 1, failure_types::uncaught_exception);
    block = [] { throw 42; };
    check(1, 1, failure_types::unknown);
    block = [] { skip("group skip"); };
    check(0, 0, failure_types::unknown);
    require(suite_log.testcases.back().skip_entries.size() == 1);
  } else if (name == "worker_failure") {
    check_worker_failure();
  } else if (name == "missing_program") {
    auto snapshot = std::make_shared<Snapshot>();
    add_listener(snapshot);
    register_test("Child", "missing", [] { fail("ran in parent"); });
    std::vector<execution_suite> suites;
    append_registered_tests(suites);
    char* missing[]{nullptr};
    for (char** args : {static_cast<char**>(nullptr), &missing[0]}) {
      require(run_plan(suites, {.isolate = true}, 1, args) == 1);
      require(snapshot->results.size() == 1);
      const auto& errors = snapshot->results.front().details;
      require(errors.size() == 1 && errors.front().phase == "process");
    }
  } else if (name == "factory_lifetime") {
    check_factory_lifetime();
  } else if (name == "retention") {
    check_retention<CleanupBase>("B");
    check_retention<CleanupDerived>("AB");
    check_retention<CleanupLeaf>("LAB");
  } else if (name == "late_properties") {
    check_late_properties("label");
    clear_listeners();
    check_late_properties("parameters");
  } else if (name == "group_cleanup_failure") {
    check_group_cleanup_failure();
  } else if (name == "setup_skip") {
    bool ran = false;
    auto status = execute_test(&ran, "prepared", [](void* state) { *static_cast<bool*>(state) = true; },
                               [](void*) {
                                 try {
                                   skip("missing prerequisite");
                                 } catch (...) {
                                   record_exception("before_each");
                                 }
                               }, nullptr);
    require(status == 0 && !ran && suite_log.testcases.back().skip_entries.size() == 1);
  } else if (name == "hook_completion") {
    auto state = std::make_shared<suite_hook_state>();
    int calls = 0;
    state->after = [&] { ++calls; };
    finish_suite_hooks(nullptr);
    finish_suite_hooks(state);
    require(!calls);
    state->entered = true;
    finish_suite_hooks(state);
    finish_suite_hooks(state);
    require(calls == 1);
  } else if (name == "null_plain_factory") {
    plain_fixture fixture{[]() -> void* { return nullptr; }, [](void*) { std::terminate(); }};
    require(execute_plain_fixture(&fixture, "bad", [](void*) { std::terminate(); }) != 0);
  } else if (name == "conditional_root") {
    require(run_tests<Conditional>(0, nullptr) == 0 && Conditional::calls == 1);
  } else if (name == "shadowed_selector") {
    int calls = 0;
    register_test("IndexedCases", "value", [&] { ++calls; });
    std::vector<execution_suite> suites;
    append_root<IndexedCases>(suites);
    append_registered_tests(suites);
    auto snapshot = std::make_shared<Snapshot>();
    add_listener(snapshot);
    require(run_plan(suites, {.test_names = {"IndexedCases.value"}}, 0, nullptr) == 0);
    require(snapshot->results.size() == 1 && calls == 1);
    require(run_plan(suites, {.test_names = {"IndexedCases.value.1"}}, 0, nullptr) == 0);
    require(snapshot->results.size() == 1 && calls == 1);
  } else if (name == "parameter_bounds") {
    check_parameter_bounds();
  } else if (name == "mixed_registration") {
    check_mixed_registration();
  } else if (name == "cleanup_output") {
    check_cleanup_output();
  } else if (name == "recursive_run") {
    int calls = 0;
    register_test("Outer", "nested", [&] {
      ++calls;
      require(run_registered_tests(0, nullptr) == 1);
      require(current_test().name == "nested");
    });
    require(run_registered_tests(0, nullptr) == 0);
    require(run_registered_tests(0, nullptr) == 0);
    require(calls == 2);
  } else if (name == "null_factory") {
    bool ran = false;
    register_test<Hooked>("Broken", "factory", [] { return std::unique_ptr<Hooked>{}; },
                          [&](Hooked&) { ran = true; });
    require(run_registered_tests(0, nullptr) == 1 && !ran);
  } else if (name == "fatal_adapter_exceptions") {
    struct unrelated {};
    int caught = 0;
    try {
      assert_no_fatal_failure([] { throw unrelated{}; });
    } catch (const unrelated&) {
      ++caught;
    }
    try {
      expect_no_fatal_failure([] { throw unrelated{}; });
    } catch (const unrelated&) {
      ++caught;
    }
    require(caught == 2);
  } else if (name == "null_jobs") {
    char program[] = "tests", jobs[] = "--jobs";
    char* arguments[]{program, jobs, nullptr};
    auto options = parse_options(3, arguments);
    require(options.should_exit && options.exit_code == 1);
  } else if (name == "unrunnable_plan") {
    execution_suite broken{.name = "InternalTests", .file = "internal_tests.cpp"};
    broken.cases.push_back({.name = "broken", .base_name = "broken"});
    require(run_plan({broken}, runner_options{}, 0, nullptr) == 1);
  } else if (name == "null_argv") {
    const auto options = parse_options(2, nullptr);
    require(options.should_exit && options.exit_code == 1);
  } else if (name == "null_argument") {
    char program[] = "tests";
    char* arguments[]{program, nullptr};
    const auto options = parse_options(2, arguments);
    require(options.should_exit && options.exit_code == 1);
  } else if (name == "null_xml_path" || name == "null_test_name") {
    char program[] = "tests";
    char xml[] = "--xml-output", test_name[] = "--test-name";
    char* arguments[]{program, name == "null_xml_path" ? xml : test_name, nullptr};
    const auto options = parse_options(3, arguments);
    require(options.should_exit && options.exit_code == 1);
  } else if (name == "help_without_program") {
    char help[] = "--help";
    char* arguments[]{nullptr, help};
    const auto options = parse_options(2, arguments);
    require(options.should_exit && options.exit_code == 0);
  } else if (name == "empty_arguments") {
    const auto options = parse_options(0, nullptr);
    require(!options.should_exit && options.test_names.empty());
  } else {
    return 2;
  }
  std::println("verified: {}", name);
}
