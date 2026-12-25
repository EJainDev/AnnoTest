bool glob_match(std::string_view pattern, std::string_view value) {
  std::size_t p = 0, v = 0, star = pattern.npos, restart = 0;
  while (v < value.size()) {
    if (p < pattern.size() && (pattern[p] == '?' || pattern[p] == value[v])) {
      ++p;
      ++v;
    } else if (p < pattern.size() && pattern[p] == '*') {
      star = p++;
      restart = v;
    } else if (star != pattern.npos) {
      p = star + 1;
      v = ++restart;
    } else
      return false;
  }
  while (p < pattern.size() && pattern[p] == '*') ++p;
  return p == pattern.size();
}
std::uint64_t shard_hash(std::string_view value) {
  std::uint64_t hash = 14695981039346656037ULL;
  for (unsigned char byte : value) {
    hash ^= byte;
    hash *= 1099511628211ULL;
  }
  return hash;
}

test_result make_result(const std::string& suite_name, const execution_case& test,
                        const test_xml_log& entry) {
  test_result result{
      suite_name,
      test.name,
      entry.failed ? test_status::failed
                   : (!entry.skip_entries.empty() ? test_status::skipped : test_status::passed),
      entry.time,
      entry.skip_entries.empty() ? "" : entry.skip_entries.front().message,
      entry.failures.size()};
  for (const auto& failure : entry.failures)
    result.details.push_back(
        {failure.type, failure.message, failure.phase, failure.cdata.location});
  for (const auto& property : entry.properties)
    result.properties.emplace_back(property.name, property.value);
  result.file = test.file;
  result.line = test.line;
  result.parameters = test.parameters;
  result.tags = test.tags;
  return result;
}

// Build once per run. Literal filters need no wildcard backtracking.
struct name_filters {
  std::unordered_set<std::string_view> literals;
  std::vector<std::string_view> globs;

  explicit name_filters(const std::vector<std::string>& patterns) {
    for (const auto& pattern : patterns) {
      if (pattern.find_first_of("*?") == std::string::npos)
        literals.insert(pattern);
      else
        globs.push_back(pattern);
    }
  }

  bool matches(std::string_view name) const {
    return literals.contains(name) || std::ranges::any_of(globs, [&](auto pattern) {
      return glob_match(pattern, name);
    });
  }
};

struct run_state {
  const runner_options& options;
  const std::unordered_set<std::string>& names;
  std::mt19937 random;
  int status;
  name_filters includes{options.includes}, excludes{options.excludes};
  bool stopped = false;
  std::unordered_map<std::string_view, std::size_t> requested_ranks;
  std::vector<test_result> results;
  std::unordered_map<std::string, const execution_case*> result_metadata;
  std::vector<suite_xml_log> reports;

  // Until a report, a listener or a nontrivial result needs full logs, keep
  // only what cannot be recovered from the execution plan. A test may install
  // a listener mid-run, so its predecessors must still be available in order.
  struct silent_pass {
    const execution_case* test;
    double time;
    unsigned repetition;
  };
  bool compact = false;
  std::vector<silent_pass> passes;

  void expand_passes() {
    if (!std::exchange(compact, false)) return;
    std::size_t next = 0;
    auto expand = [&](suite_xml_log& log, std::size_t suite, std::size_t count) {
      log.testcases.reserve(count + 1);
      for (std::size_t i = 0; i < count; ++i) {
        const auto& [test, time, repetition] = passes[next++];
        auto& entry = log.testcases.emplace_back();
        entry.test_class = log.name;
        entry.name = test->name;
        entry.time = time;
        entry.file = test->file;
        entry.line = test->line;
        if (!test->parameters.empty())
          entry.properties.push_back({"parameters", test->parameters});
        entry.properties.push_back({"repetition", std::to_string(repetition + 1)});
        deferred.push_back({suite, i, test});
      }
    };
    deferred.reserve(passes.size());
    for (std::size_t i = 0; i < reports.size(); ++i)
      expand(reports[i], i, reports[i].total_tests);
    expand(suite_log, reports.size(), passes.size() - next);
    std::vector<silent_pass>().swap(passes);
  }

  struct pending_result {
    std::size_t suite, index;
    const execution_case* test;
  };
  std::vector<pending_result> deferred;

  void materialize_results() {
    if (deferred.empty()) return;
    results.reserve(deferred.size());
    for (auto [suite, index, test] : deferred) {
      const auto& log = suite == reports.size() ? suite_log : reports[suite];
      results.push_back(make_result(log.name, *test, log.testcases[index]));
    }
    deferred.clear();
  }

  void run_suite(execution_suite& suite, int argc, char** argv);
};

void run_state::run_suite(execution_suite& suite, int argc, char** argv) {
  auto has_tag = [](const auto& requested, const auto& actual) {
    return std::ranges::any_of(
        requested, [&](const auto& tag) { return std::ranges::find(actual, tag) != actual.end(); });
  };
  auto started = begin_suite(suite.name, suite.file.c_str(), !options.test_names.empty(),
                             !options.xml_output.empty());
  const auto prior_passes = passes.size();
  select_listeners(suite.name);
  notify_listeners("on_suite_start",
                   [&](test_listener& listener) { listener.on_suite_start(suite.name); });
  std::vector<execution_case*> selected;
  selected.reserve(suite.cases.size());
  std::vector<std::size_t> ranks;
  if (!requested_ranks.empty()) ranks.resize(suite.cases.size());
  for (auto& test : suite.cases) {
    if (options.test_names.empty() && options.includes.empty() && options.excludes.empty() &&
        options.shard_count == 1 && options.include_tags.empty() && options.exclude_tags.empty()) {
      selected.push_back(&test);
      continue;
    }
    const auto name = suite.name + "." + test.name;
    if (!requested_ranks.empty()) {
      auto exact = requested_ranks.find(name);
      auto rank = exact == requested_ranks.end() ? options.test_names.size() : exact->second;
      if (test.name != test.base_name) {
        const auto base = suite.name + "." + test.base_name;
        auto group = requested_ranks.find(base);
        // A concrete test shadows a group selector with the same name.
        if (group != requested_ranks.end() && (exact != requested_ranks.end() || !names.contains(base)))
          rank = std::min(rank, group->second);
      }
      if (rank == options.test_names.size()) continue;
      ranks[&test - suite.cases.data()] = rank;
    }
    if (!options.includes.empty() && !includes.matches(name)) continue;
    if (excludes.matches(name)) continue;
    if (!options.include_tags.empty() && !has_tag(options.include_tags, test.tags)) continue;
    if (has_tag(options.exclude_tags, test.tags)) continue;
    if (options.shard_count > 1 && shard_hash(name) % options.shard_count != options.shard_index)
      continue;
    selected.push_back(&test);
  }
  if (!requested_ranks.empty()) {
    // All pointers refer to the same contiguous suite.cases array.
    std::stable_sort(selected.begin(), selected.end(), [&](auto* a, auto* b) {
      if (a->base_name != b->base_name) return a < b;
      return ranks[a - suite.cases.data()] < ranks[b - suite.cases.data()];
    });
  }
  struct invocation {
    execution_case* test;
    unsigned repetition;
  };
  std::vector<invocation> invocations;
  std::size_t invocation_count = 0;
  if (options.shuffle) invocations.reserve(selected.size());
  for (auto* test : selected) {
    if (test->repetitions > 1000000 / options.repeat)
      throw std::logic_error("Combined test repetitions must not exceed 1000000");
    auto count = options.worker ? 1u : test->repetitions;
    invocation_count += count;
    if (options.shuffle)
      for (unsigned repetition = 0; repetition < count; ++repetition)
        invocations.push_back({test, repetition});
  }
  // Avoid relocating large logs on repeated runs. Bound speculative storage
  // for very high repeat counts and fail-fast runs.
  auto planned = std::min<std::size_t>(invocation_count, 32768);
  if (!options.fail_fast && planned && options.repeat <= 32768 / planned)
    planned *= options.repeat;
  if (compact) {
    if (passes.empty()) passes.reserve(planned);
  } else {
    suite_log.testcases.reserve(planned + 1);
    if (deferred.empty() && results.empty()) deferred.reserve(planned);
  }
  auto accept = [&](test_xml_log&& entry, execution_case& test, unsigned repetition,
                    test_context* context = nullptr) {
    auto* previous_context = active_context;
    active_context = context;
    expand_passes();
    entry.file = test.file;
    entry.line = test.line;
    if (entry.failed) {
      if (break_on_failure && (options.isolate || options.jobs > 1 || test.timeout_seconds > 0 ||
                               options.timeout_seconds > 0))
        debugger_break();
      status = 1;
      if (options.fail_fast) stopped = true;
    }
    std::erase_if(entry.properties, [](const auto& property) {
      return property.name == "repetition" || property.name == "tags";
    });
    entry.properties.push_back({"repetition", std::to_string(repetition + 1)});
    if (!test.tags.empty()) {
      std::string labels;
      for (const auto& label : test.tags) {
        if (!labels.empty()) labels += ",";
        labels += label;
      }
      entry.properties.push_back({"tags", labels});
    }
    // JSON needs only the plan's immutable tags and parameters, once per case.
    if (context && !options.json_output.empty() && (!test.tags.empty() || !test.parameters.empty()))
      result_metadata.try_emplace(suite.name + "." + test.name, &test);
    // Keep only an index into the existing log until a consumer needs
    // snapshots. A listener may be registered by a later test.
    if (listeners.empty() && selected_listeners.empty() && context && results.empty()) {
      deferred.push_back({reports.size(), suite_log.testcases.size(), &test});
    } else {
      materialize_results();
      auto result = make_result(suite.name, test, entry);
      if (!selected_listeners.empty()) {
        result.standard_output = entry.sysout;
        result.standard_error = entry.syserr;
        notify_listeners("on_test_end",
                         [&](test_listener& listener) { listener.on_test_end(result); });
      }
      results.push_back(std::move(result));
    }
    suite_log.testcases.push_back(std::move(entry));
    active_context = previous_context;
  };
  for (unsigned repetition = 0; repetition < options.repeat && !stopped; ++repetition) {
    // In declaration order a cursor suffices, even for a million repeats.
    std::size_t selected_index = 0;
    unsigned within_test = 0;
    if (options.shuffle) std::shuffle(invocations.begin(), invocations.end(), random);
    for (std::size_t offset = 0; offset < invocation_count && !stopped;) {
      struct pending {
        execution_case* test;
        std::future<test_xml_log> result;
        std::optional<test_xml_log> immediate;
        std::unique_ptr<test_context> context;
        bool isolated = false;
        unsigned repetition = 0;
      };
      std::vector<pending> workers;
      for (unsigned slot = 0; slot < options.jobs && offset < invocation_count && !stopped;
           ++slot, ++offset) {
        auto& test = *(options.shuffle ? invocations[offset].test : selected[selected_index]);
        auto index = options.shuffle ? invocations[offset].repetition : within_test;
        if (!options.shuffle && (options.worker || ++within_test == test.repetitions)) {
          ++selected_index;
          within_test = 0;
        }
        auto case_repetition = options.worker
                                   ? options.worker_repetition
                                   : repetition * test.repetitions + index;
        bool isolate = !options.worker && (options.isolate || options.jobs > 1 ||
                                           options.timeout_seconds > 0 || test.timeout_seconds > 0);
        // Only queued cases outlive this iteration. Keep ordinary contexts
        // on the stack, including their resource scope and temporary directory.
        std::optional<test_context> local;
        std::unique_ptr<test_context> queued;
        if (isolate || !test.conditions.empty() || !test.skip_reason.empty() ||
            (test.disabled && !options.run_disabled))
          queued = std::make_unique<test_context>();
        auto* context = queued ? queued.get() : &local.emplace();
        context->suite = suite.name;
        context->name = test.name;
        context->parameters = test.parameters;
        context->tags = test.tags;
        context->repetition = case_repetition;
        active_context = context;
        notify_listeners("on_test_start", [&](test_listener& listener) {
          listener.on_test_start(suite.name, test.name);
        });
        auto skipped = test.skip_reason;
        if (test.disabled && !options.run_disabled) skipped = "Disabled test";
        std::optional<test_xml_log> preparation;
        if (skipped.empty() && !isolate && !test.conditions.empty()) {
          bool previous = quiet_execution;
          quiet_execution = true;
          execute_test(
              &test, test.name,
              [](void* pointer) {
                current_phase = "condition";
                auto& test = *static_cast<execution_case*>(pointer);
                if (auto reason = condition_skip(test.conditions, current_test())) skip(*reason);
              },
              nullptr, nullptr, false);
          quiet_execution = previous;
          preparation = std::move(suite_log.testcases.back());
          suite_log.testcases.pop_back();
        }
        if (!skipped.empty()) {
          test_xml_log entry{.test_class = suite.name, .name = test.name};
          entry.skip_entries.push_back({skipped});
          workers.push_back({&test, {}, std::move(entry), std::move(queued), false, case_repetition});
        } else if (preparation && (preparation->failed || !preparation->skip_entries.empty())) {
          workers.push_back({&test, {}, std::move(preparation), std::move(queued), false, case_repetition});
        } else if (isolate) {
          workers.push_back({&test,
                             std::async(std::launch::async,
                                        [&, target = &test, case_repetition] {
                                          return run_isolated(suite, *target, case_repetition,
                                                              options, argc, argv);
                                        }),
                             std::nullopt, std::move(queued), true, case_repetition});
        } else {
          active_context = context;
          auto size = suite_log.testcases.size();
          try {
            if (!test.run) throw std::logic_error("Test has no runnable callback");
            test.run();
          } catch (...) {
            if (suite_log.testcases.size() == size)
              suite_log.testcases.push_back({.test_class = suite.name, .name = test.name});
            current_phase = "runner";
            record_exception(current_phase);
            std::println(std::cerr, "{}", suite_log.testcases.back().failures.back().message);
            suite_log.testcases.back().failed = true;
            suite_log.testcases.back().errors = 1;
          }
          active_context = nullptr;
          auto& completed = suite_log.testcases.back();
          if (compact && !preparation && listeners.empty() && selected_listeners.empty() &&
              !completed.failed && !completed.errors && completed.skip_entries.empty() &&
              completed.failures.empty() && completed.sysout.empty() && completed.syserr.empty() &&
              test.tags.empty() &&
              // The plan can reproduce the standard parameter property for a
              // late listener. Keep the full log for user-defined overrides.
              (completed.properties.empty() ||
               (completed.properties.size() == 1 && !test.parameters.empty() &&
                completed.properties.front().name == "parameters" &&
                completed.properties.front().value == test.parameters))) {
            passes.push_back({&test, completed.time, case_repetition});
            suite_log.testcases.pop_back();
            continue;
          }
          auto entry = std::move(completed);
          suite_log.testcases.pop_back();
          if (preparation) {
            entry.sysout = preparation->sysout + entry.sysout;
            entry.syserr = preparation->syserr + entry.syserr;
          }
          if (!test.parameters.empty() &&
              std::ranges::none_of(entry.properties, [](const auto& property) {
                return property.name == "parameters";
              }))
            entry.properties.push_back({"parameters", test.parameters});

          if (entry.failed && options.fail_fast) stopped = true;
          // In-process execution is serial. No worker needs to own this result.
          accept(std::move(entry), test, case_repetition, context);
        }
        active_context = nullptr;
      }
      for (auto& worker : workers) {
        auto entry = worker.immediate ? std::move(*worker.immediate) : worker.result.get();
        active_context = worker.context.get();
        // Worker output is captured. Brief mode still promises failure diagnostics.
        if (options.brief && entry.failed) {
          std::println("{}: Failed", worker.test->name);
          for (const auto& failure : entry.failures)
            std::println(std::cerr, "{}", failure.cdata);
        }
        if (worker.isolated)
          for (const auto& failure : entry.failures)
            notify_listeners("on_assertion", [&](test_listener& listener) {
              listener.on_assertion({failure.message, failure.phase, failure.cdata.location});
            });
        accept(std::move(entry), *worker.test, worker.repetition, worker.context.get());
        active_context = nullptr;
      }
    }
  }
  std::unordered_set<std::string> finished_groups;
  for (auto& test : suite.cases)
    if (test.finish_group && finished_groups.insert(test.group_name).second) {
      test_context context{.suite = suite.name, .name = test.group_name + "._teardown"};
      active_context = &context;
      execute_cleanup(context.name, test.finish_group);
      active_context = nullptr;
      auto entry = std::move(suite_log.testcases.back());
      suite_log.testcases.pop_back();
      if (entry.failed || !entry.sysout.empty() || !entry.syserr.empty()) {
        if (entry.failed) status = 1;
        // Worker teardown belongs to its selected case, preserving the single-case protocol.
        if (options.worker && !suite_log.testcases.empty()) {
          auto& target = suite_log.testcases.back();
          target.failures.insert(target.failures.end(), entry.failures.begin(),
                                 entry.failures.end());
          target.failed |= entry.failed;
          target.errors += entry.errors;
          target.sysout += entry.sysout;
          target.syserr += entry.syserr;
        } else if (entry.failed) {
          execution_case cleanup_case{.name = entry.name};
          notify_listeners("on_test_start", [&](test_listener& listener) {
            listener.on_test_start(suite.name, entry.name);
          });
          accept(std::move(entry), cleanup_case, 0);
        } else if (!suite_log.testcases.empty()) {
          suite_log.testcases.back().sysout += entry.sysout;
          suite_log.testcases.back().syserr += entry.syserr;
        }
      }
    }
  suite_log.total_tests = compact ? passes.size() - prior_passes : suite_log.testcases.size();
  suite_log.failed = suite_log.skipped = suite_log.errors = 0;
  for (const auto& test : suite_log.testcases) {
    suite_log.failed += test.failed;
    suite_log.skipped += !test.skip_entries.empty();
    suite_log.errors += test.errors;
  }
  suite_log.time =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
  notify_listeners("on_suite_end",
                   [&](test_listener& listener) { listener.on_suite_end(suite.name); });
  reports.push_back(std::move(suite_log));
}
