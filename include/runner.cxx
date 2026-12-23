module;

#include <cstdio>

#include "annotest_platform.h"

module annotest;

import std;

namespace annotest {

namespace {
// clang-format off
#include "runtime/worker.inc"
#include "runtime/reporting.inc"
#include "runtime/listing.inc"
#include "runtime/scheduling.inc"
// clang-format on
}  // namespace

int run_plan(std::vector<execution_suite> suites, const runner_options& requested_options, int argc,
             char** argv) {
  auto options = requested_options;
  if (options.worker) {
    options.repeat = 1;
    options.shard_count = 1;
    options.shard_index = 0;
    options.xml_output.clear();
    options.json_output.clear();
  }
  // Capturing stdout and the active logger are process-wide. Reject recursive runs explicitly.
  static std::atomic_flag running{};
  if (running.test_and_set()) throw std::logic_error("Recursive test runners are unsupported");
  struct guard {
    std::atomic_flag& value;
    ~guard() {
      active_context = nullptr;
      current_phase.clear();
      listener_selection_active = false;
      selected_listeners.clear();
      quiet_execution = false;
      brief_output = false;
      capture_output = true;
      break_on_failure = false;
      trace_cache().reset();
#ifdef __linux__
      annotest_platform::clear_console_cache();
#endif
      value.clear();
    }
  } cleanup{running};
  observer_failures.clear();
  brief_output = options.brief;
  break_on_failure = options.break_on_failure && !options.worker;
  // commit_suite validated local names. With distinct, dot-free suite names
  // those checks also prove full-name uniqueness until cases are added.
  bool index_names = !options.test_names.empty() || !registered_cases.empty();
  for (auto& suite : suites) {
    if (suite.name.contains('.')) index_names = true;
    select_listeners(suite.name);
    suite_log.reset();
    suite_log.name = suite.name;
    if (std::ranges::none_of(suite.cases, [](const auto& test) { return bool(test.expand); }))
      continue;
    index_names = true;
    std::vector<execution_case> expanded;
    bool previous = quiet_execution;
    quiet_execution = true;
    for (auto& test : suite.cases) {
      if (test.expand && (options.list_tests || !test.disabled || options.run_disabled)) {
        auto children = test.expand();
        for (auto& child : children) expanded.push_back(std::move(child));
      } else
        expanded.push_back(std::move(test));
    }
    quiet_execution = previous;
    suite.cases = std::move(expanded);
  }
  std::unordered_set<std::string> names, bases;
  std::unordered_set<std::string_view> suite_names;
  suite_names.reserve(suites.size());
  for (const auto& suite : suites) {
    if (!suite_names.insert(suite.name).second)
      throw std::logic_error("Duplicate suite name: " + suite.name);
    if (!index_names && listeners.empty()) continue;
    for (const auto& test : suite.cases) {
      if (index_names && !names.insert(suite.name + "." + test.name).second)
        throw std::logic_error("Duplicate full test name: " + suite.name + "." + test.name);
      if (!options.test_names.empty()) bases.insert(suite.name + "." + test.base_name);
      select_listeners(suite.name);
      notify_listeners("on_discovery", [&](test_listener& listener) {
        listener.on_discovery(suite.name, test.name);
        listener.on_test_discovered({suite.name, test.name, test.file, test.parameters, test.line,
                                     test.tags, test.disabled});
      });
    }
  }
  if (options.list_tests) return list_tests(suites, options);
  // Keep discovery quiet even when tests write directly to the console.
  capture_output = options.worker || options.capture.value_or(
      !options.xml_output.empty() || !options.json_output.empty() || !listeners.empty());

  bool unknown_names = false;
  for (const auto& requested : options.test_names) {
    if (!names.contains(requested) && !bases.contains(requested)) {
      // Preserve a useful diagnostic for malformed parameter selectors.
      auto dot = requested.rfind('.');
      if (std::ranges::any_of(bases,
                              [&](const auto& base) { return requested.starts_with(base + "."); }))
        std::println(std::cerr, "Invalid parameterization: {}", requested);
      else
        std::println(std::cerr, "Warning: The following test names were not found: {}", requested);
      unknown_names = true;
    }
  }
  // Only base-name disambiguation needs the full-name index during execution.
  decltype(bases){}.swap(bases);
  decltype(suite_names){}.swap(suite_names);
  if (options.test_names.empty()) decltype(names){}.swap(names);
  unsigned seed = options.seed;
  if (options.shuffle && !options.seed_given) seed = std::random_device{}();
  if (options.shuffle) std::println("Shuffle seed: {}", seed);
  run_state run{options, names, std::mt19937(seed), unknown_names ? 1 : 0};
  run.compact = !options.worker && options.xml_output.empty() && options.json_output.empty() &&
                listeners.empty() && observer_failures.empty() &&
                std::ranges::none_of(suites, [](const auto& suite) {
                  return suite.finish_fixture || std::ranges::any_of(suite.cases, [](const auto& test) {
                    return bool(test.finish_group);
                  });
                });
  run.reports.reserve(suites.size());
  run.requested_ranks.reserve(options.test_names.size());
  for (std::size_t i = 0; i < options.test_names.size(); ++i)
    run.requested_ranks.try_emplace(options.test_names[i], i);
  for (auto& suite : suites) run.run_suite(suite, argc, argv);

  if (run.compact) {
    if (listeners.empty() && observer_failures.empty()) {
      if (options.brief) print_summary(run.reports);
      return run.status;
    }
    run.expand_passes();
  }
  auto& reports = run.reports;
  auto& status = run.status;
  for (std::size_t i = suites.size(); i-- > 0;) {
    auto& suite = suites[i];
    select_listeners(suite.name);
    if (!suite.finish_fixture) continue;
    run.materialize_results();
    suite_log = std::move(reports[i]);
    test_context context{.suite = suite.name, .name = "_fixture_teardown"};
    active_context = &context;
    if (suite.finish_fixture) {
      execute_cleanup(context.name, suite.finish_fixture);
      auto entry = std::move(suite_log.testcases.back());
      suite_log.testcases.pop_back();
      // A parent selected only through a nested suite has no case of its own.
      // Preserve its successful cleanup output on the last participating descendant.
      test_xml_log* target = suite_log.testcases.empty() ? nullptr : &suite_log.testcases.back();
      if (!target) {
        for (std::size_t child = i + 1; child < reports.size(); ++child)
          if (reports[child].name.starts_with(suite.name + ".") &&
              !reports[child].testcases.empty())
            target = &reports[child].testcases.back();
      }
      if (options.worker && target) {
        target->failures.insert(target->failures.end(), entry.failures.begin(),
                                entry.failures.end());
        target->failed |= entry.failed;
        target->errors += entry.errors;
        if (target->failed) target->skip_entries.clear();
        target->sysout += entry.sysout;
        target->syserr += entry.syserr;
        status |= entry.failed;
      } else if (entry.failed) {
        status = 1;
        test_result result{suite.name, entry.name, test_status::failed,
                           entry.time, "",         entry.failures.size()};
        for (const auto& failure : entry.failures)
          result.details.push_back(
              {failure.type, failure.message, failure.phase, failure.cdata.location});
        result.standard_output = entry.sysout;
        result.standard_error = entry.syserr;
        notify_listeners("on_test_start", [&](test_listener& listener) {
          listener.on_test_start(suite.name, entry.name);
        });
        notify_listeners("on_test_end",
                         [&](test_listener& listener) { listener.on_test_end(result); });
        run.results.push_back(std::move(result));
        suite_log.testcases.push_back(std::move(entry));
      } else if (target) {
        target->sysout += entry.sysout;
        target->syserr += entry.syserr;
      }
    }
    active_context = nullptr;
    reports[i] = std::move(suite_log);
  }
  if (!listeners.empty()) run.materialize_results();
  return finish_run(options, run.results, reports, status, run.result_metadata);
}

}  // namespace annotest
