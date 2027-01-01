module;

#include <cstdio>

#include "../annotest_platform.h"

module annotest;

import std;

namespace annotest {

void debugger_break() { annotest_platform::debugger_break(); }
inline bool suite_hook_execution = false;

#include "capture.inc"

void record_exception(const std::string& phase) {
  try {
    throw;
  } catch (const skip_error& e) {
    suite_log.testcases.back().skip_entries.push_back({e.reason});
  } catch (const assertion_error& e) {
    // Assertion helpers have already recorded their failure; manually thrown errors have not.
    if (!e.recorded()) {
      suite_log.add_failure({failure_types::assertion, e.message(), {.message = e.message()}});
    }
  } catch (const std::exception& e) {
    auto msg = std::format("{}: {}", phase, e.what());
    suite_log.add_failure({failure_types::uncaught_exception, msg, {.message = msg}});
  } catch (...) {
    auto msg = phase + ": unknown exception";
    suite_log.add_failure({failure_types::unknown, msg, {.message = msg}});
  }
}

int execute_plain_fixture(void* state, std::string_view name, test_callback body) {
  struct invocation {
    plain_fixture& fixture;
    test_callback body;
    void* value = nullptr;
  } call{*static_cast<plain_fixture*>(state), body};
  return execute_test(
      &call, name,
      [](void* p) {
        auto& c = *static_cast<invocation*>(p);
        c.body(c.value);
      },
      [](void* p) {
        auto& c = *static_cast<invocation*>(p);
        current_phase = "constructor";
        c.value = c.fixture.create();
        if (!c.value) throw std::logic_error("Fixture factory returned null");
      },
      [](void* p) {
        auto& c = *static_cast<invocation*>(p);
        if (c.value) {
          current_phase = "destructor";
          c.fixture.destroy(c.value);
        }
      });
}

int execute_test(void* context, std::string_view name, test_callback test, test_callback before,
                 test_callback after, bool extensions) {
  if (!suite_hook_execution) annotest_platform::reset_death_ordinal();
  contract_violation_occurred = false;
  traces.clear();
  auto& entry = suite_log.testcases.emplace_back();
  entry.test_class = suite_log.name;
  entry.name = name;
  auto start = std::chrono::steady_clock::now();
  {
    std::optional<std_streams> streams;
#ifdef _WIN32
    if (capture_output && !annotest_platform::death_child_active()) streams.emplace();
#else
    if (capture_output) streams.emplace();
#endif
    bool ready = true;
    std::vector<std::shared_ptr<test_listener>> entered;
    try {
      current_phase = "extension_setup";
      if (extensions) begin_extensions(entered);
    } catch (...) {
      record_exception(current_phase);
      ready = false;
    }
    if (ready && before) {
      current_phase = "before_each";
      try {
        before(context);
      } catch (...) {
        record_exception(current_phase);
        ready = false;
      }
    }
    if (ready && suite_log.testcases.back().skip_entries.empty()) {
      current_phase = "test";
      try {
        test(context);
      } catch (...) {
        record_exception(current_phase);
      }
    }
    if (after) {
      current_phase = "after_each";
      try {
        after(context);
      } catch (...) {
        record_exception(current_phase);
      }
    }
    if (extensions) {
      end_extensions(entered);
      if (active_context) {
        active_context->resources.clear();
        active_context->directory.reset();
      }
    }
  }
  if (std::exchange(contract_violation_occurred, false)) {
    suite_log.add_failure({failure_types::contract_violation,
                           "Unexpected contract violation",
                           {.message = "Unexpected contract violation"}});
  }
  auto& result = suite_log.testcases.back();
  result.time = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  for (const auto& failure : result.failures) {
    if (failure.type == failure_types::uncaught_exception ||
        failure.type == failure_types::unknown || failure.type == failure_types::contract_violation)
      ++result.errors;
  }
  result.failed = !result.failures.empty();
  suite_log.failed += result.failed;
  suite_log.errors += result.errors;
  if (result.failed)
    result.skip_entries.clear();
  else if (!result.skip_entries.empty())
    ++suite_log.skipped;
  if (!quiet_execution && (!brief_output || result.failed))
    std::println("{}: {}", name,
                 result.failed ? "Failed" : (!result.skip_entries.empty() ? "Skipped" : "Passed"));
  current_phase.clear();
  if (!quiet_execution)
    for (const auto& failure : result.failures) std::println(std::cerr, "{}", failure.cdata);
  return result.failed ? 1 : 0;
}

void begin_extensions(std::vector<std::shared_ptr<test_listener>>& entered) {
  current_phase = "extension_setup";
  for (const auto& listener : listener_snapshot()) {
    entered.push_back(listener);
    listener->before_test();
  }
}
void end_extensions(std::span<const std::shared_ptr<test_listener>> entered) {
  for (auto it = entered.rbegin(); it != entered.rend(); ++it) {
    current_phase = "extension_cleanup";
    try {
      (*it)->after_test();
    } catch (...) {
      record_exception(current_phase);
    }
  }
}
int execute_cleanup(std::string_view name, std::function<void()> cleanup) {
  bool previous = quiet_execution;
  quiet_execution = true;
  struct guard {
    bool previous;
    ~guard() { quiet_execution = previous; }
  } restore{previous};
  return execute_test(
      &cleanup, name, [](void* p) { (*static_cast<std::function<void()>*>(p))(); }, nullptr,
      nullptr, false);
}

void ensure_suite_hooks(const std::shared_ptr<suite_hook_state>& state) {
  if (!state) return;
  ensure_suite_hooks(state->parent);
  if (!state->has_hooks) return;
  if (!state->entered) {
    state->entered = true;
    struct context_guard {
      test_context* previous = active_context;
      bool quiet = quiet_execution;
      bool hook = suite_hook_execution;
      bool contract = contract_violation_occurred;
      std::vector<std::string> saved_traces = std::move(traces);
      std::string phase = std::move(current_phase);
      ~context_guard() {
        active_context = previous;
        quiet_execution = quiet;
        suite_hook_execution = hook;
        contract_violation_occurred = contract || contract_violation_occurred;
        traces = std::move(saved_traces);
        current_phase = std::move(phase);
      }
    } restore;
    active_context = &state->context;
    quiet_execution = true;
    suite_hook_execution = true;
    auto name = suite_log.testcases.back().name;
    try {
      execute_test(
          state.get(), name,
          [](void* pointer) { static_cast<suite_hook_state*>(pointer)->before(); }, nullptr,
          nullptr, false);
    } catch (...) {
      current_phase = "before_all";
      record_exception(current_phase);
      suite_log.testcases.back().failed = true;
    }
    state->preparation = std::move(suite_log.testcases.back());
    suite_log.testcases.pop_back();
  }
  auto& entry = suite_log.testcases.back();
  entry.properties.insert(entry.properties.end(), state->preparation.properties.begin(),
                          state->preparation.properties.end());
  if (!std::exchange(state->claimed, true)) {
    std::cout << state->preparation.sysout;
    std::cerr << state->preparation.syserr;
  }
  if (state->preparation.failed) {
    entry.failures.insert(entry.failures.end(), state->preparation.failures.begin(),
                          state->preparation.failures.end());
    throw assertion_error{"Suite setup failed", true};
  }
  if (!state->preparation.skip_entries.empty())
    skip(state->preparation.skip_entries.front().message);
}

void finish_suite_hooks(const std::shared_ptr<suite_hook_state>& state) {
  if (!state || !state->entered || std::exchange(state->finished, true)) return;
  auto* previous = active_context;
  active_context = &state->context;
  state->after();
  state->context.resources.clear();
  state->context.directory.reset();
  active_context = previous;
}

std::chrono::steady_clock::time_point begin_suite(std::string_view suite_name, const char* file,
                                                  bool filtered, bool timestamp) {
  suite_log.reset();
  auto suite_start = std::chrono::steady_clock::now();
  suite_log.name = std::string(suite_name);
  suite_log.file = file;
  suite_log.total_tests = 0;
  if (timestamp) {
    // The report timestamp is always UTC ISO-8601. Computing the civil date
    // directly avoids instantiating the generic chrono formatting engine.
    using namespace std::chrono;
    const auto now = floor<seconds>(system_clock::now());
    const auto day = floor<days>(now);
    const year_month_day date{day};
    const hh_mm_ss time{now - day};
    char result[32];
    const int year = int(date.year());
    std::snprintf(result, sizeof(result), "%s%04u-%02u-%02uT%02lld:%02lld:%02lldZ",
                  year < 0 ? "-" : "", static_cast<unsigned>(year < 0 ? -year : year),
                  unsigned(date.month()), unsigned(date.day()),
                  static_cast<long long>(time.hours().count()),
                  static_cast<long long>(time.minutes().count()),
                  static_cast<long long>(time.seconds().count()));
    suite_log.timestamp = result;
  }

  if (brief_output) return suite_start;
  if (!filtered) {
    std::println("Running tests in suite {}", suite_name);
  } else {
    std::println("Running specified tests in suite {}", suite_name);
  }

  return suite_start;
}


}  // namespace annotest
