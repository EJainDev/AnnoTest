struct runner_options {
  std::vector<std::string> includes, excludes, include_tags, exclude_tags;
  bool run_disabled = false, shuffle = false, fail_fast = false, isolate = false, worker = false;
  bool seed_given = false;
  unsigned worker_repetition = 0;
  unsigned repeat = 1, seed = 0, shard_count = 1, shard_index = 0, jobs = 1;
  double timeout_seconds = 0;
  std::string worker_result;
  bool list_tests = false, list_json = false;
  bool should_exit = false;
  int exit_code = 0;
  std::string xml_output, json_output;
  bool brief = false, break_on_failure = false;
  std::optional<bool> capture;
  std::vector<std::string> test_names;
};

runner_options parse_options(int argc, char** argv);

struct discovered_test {
  const char* name = nullptr;
  bool parameterized = false;
  int parameter_count = 0;
  bool disabled = false;
  bool has_required_os = false;
  std::span<const operating_system> required_os;
  std::span<const operating_system> disallowed_os;
  test_callback body = nullptr;
  int (*run)(void*, int) = nullptr;
  int (*execute)(void*, std::string_view, test_callback) = nullptr;
};

template <auto Suite, typename T>
int execute_discovered_test(void* context, std::string_view name, test_callback body) {
  return execute_static_fixture<Suite>(*static_cast<fixture_state<T>*>(context), name, body);
}

template <auto Suite, internal_test Test, typename T>
int run_discovered_test(void* context, int index) {
  auto& s = *static_cast<fixture_state<T>*>(context);
  if constexpr (Test.parameterized) {
    if constexpr (Test.parameterization_type == parameterization_types::Value) {
      return run_parameterized_test<Suite, Test>(s, index);
    } else if constexpr (Test.parameterization_type == parameterization_types::Template) {
      return run_parameterized_template_test<Suite, Test>(s, index);
    } else {
      return run_parameterized_dual_test<Suite, Test>(s, index);
    }
  } else {
    static constexpr auto name = Test.name;
    return run_test<Suite, Test.test>(s, name);
  }
}

template <auto Suite, internal_test Test, typename T>
consteval discovered_test describe_test() {
  discovered_test entry{.name = Test.name,
                        .parameterized = Test.parameterized,
                        .parameter_count = Test.num_parameterizations,
                        .disabled = Test.disabled,
                        .has_required_os = Test.has_requires_os};
  if constexpr (!Test.runtime_parameters && !Test.dynamic && Test.parameterized) {
    entry.run = run_discovered_test<Suite, Test, T>;
  } else if constexpr (not_has_required_parameter<Test.test>()) {
    entry.body = invoke_test_method<Test.test, T>;
    entry.execute = execute_discovered_test<Suite, T>;
  }
  if constexpr (Test.has_requires_os) {
    static constexpr auto annotation =
        std::meta::extract<typename[:std::meta::type_of(Test.requires_os_annotation):]>(
            Test.requires_os_annotation);
    entry.required_os = std::define_static_array(annotation.os);
  }
  if constexpr (Test.has_disallows_os) {
    static constexpr auto annotation =
        std::meta::extract<typename[:std::meta::type_of(Test.disallows_os_annotation):]>(
            Test.disallows_os_annotation);
    entry.disallowed_os = std::define_static_array(annotation.os);
  }
  return entry;
}

std::chrono::steady_clock::time_point begin_suite(std::string_view suite_name, const char* file,
                                                  bool filtered, bool timestamp);

struct execution_case {
  std::string name, base_name, parameters;
  std::string file;
  std::size_t line = 0;
  std::vector<std::string> tags;
  std::string skip_reason;
  bool disabled = false;
  bool discovery_failed = false;
  double timeout_seconds = 0;
  unsigned repetitions = 1;
  std::vector<std::function<std::optional<std::string>(const test_context&)>> conditions;
  std::function<int()> run;
  std::string group_name;
  std::function<void()> finish_group;
  std::function<std::vector<execution_case>()> expand;
  std::function<void(std::shared_ptr<suite_hook_state>)> set_suite_hooks;
};
using execution_conditions =
    std::vector<std::function<std::optional<std::string>(const test_context&)>>;

execution_case make_execution_case(const discovered_test& description, static_tags tags,
                                   const std::source_location& location, bool disabled,
                                   double timeout, unsigned repetitions,
                                   const std::vector<std::string>& inherited_tags,
                                   const execution_conditions& conditions);

template <std::meta::info Reflection>
void append_conditions(execution_conditions& conditions) {
  template for (constexpr auto annotation :
                std::define_static_array(expanded_annotations(Reflection))) {
    if constexpr (std::meta::has_template_arguments(std::meta::type_of(annotation))) {
      constexpr auto kind = std::meta::template_of(std::meta::type_of(annotation));
      if constexpr (kind == ^^enabled_if || kind == ^^disabled_if) {
        using Policy = typename[:std::meta::type_of(annotation):];
        static_assert(
            std::is_invocable_r_v<bool, decltype(Policy::predicate), const test_context&> ||
                std::is_invocable_r_v<bool, decltype(Policy::predicate)>,
            "Execution conditions must return bool and accept no arguments or const test_context&");
        constexpr auto value = std::meta::extract<Policy>(annotation);
        constexpr bool enabled = kind == ^^enabled_if;
        conditions.push_back([reason = std::string(value.reason)](
                                 const test_context& context) -> std::optional<std::string> {
          bool matched;
          if constexpr (std::is_invocable_r_v<bool, decltype(Policy::predicate),
                                              const test_context&>)
            matched = std::invoke(Policy::predicate, context);
          else if constexpr (std::is_invocable_r_v<bool, decltype(Policy::predicate)>)
            matched = std::invoke(Policy::predicate);
          else
            matched = false;
          if (matched == enabled) return std::nullopt;
          return reason.empty() ? "Execution condition disabled test" : reason;
        });
      }
    }
  }
}
std::optional<std::string> condition_skip(const execution_conditions& conditions,
                                          const test_context& context);

template <std::meta::info Reflection>
void append_suite_conditions(execution_conditions& conditions) {
  template for (constexpr auto base : std::define_static_array(
                    std::meta::bases_of(Reflection, std::meta::access_context::unchecked()))) {
    if constexpr (std::meta::is_public(base))
      append_suite_conditions<std::meta::type_of(base)>(conditions);
  }
  append_conditions<Reflection>(conditions);
}
struct execution_suite {
  std::string name, file;
  std::vector<execution_case> cases;
  std::function<void()> finish_fixture;
  std::shared_ptr<suite_hook_state> suite_hooks;
  std::type_index fixture_type = typeid(void);
};

void set_fixture_cleanup(execution_suite& output, std::shared_ptr<void> fixture,
                         void (*cleanup)(void*), std::shared_ptr<suite_hook_state> hooks);

// Keep aggregate execution_suite available to implementation clients while
// compiling its construction and destruction once in the runtime module.
struct suite_builder {
  execution_suite suite;
  suite_builder(std::string name, std::string file);
  suite_builder(std::string_view prefix, std::string_view name, std::string_view suffix,
                 std::string_view file);
  ~suite_builder();
};
void commit_suite(std::vector<execution_suite>& suites, execution_suite& suite);
struct static_test_description {
  discovered_test test;
  static_tags tags;
  std::source_location location;
  double timeout_seconds;
  unsigned repetitions;
  void (*conditions)(execution_conditions&) = nullptr;
  std::string (*parameters)(int) = nullptr;
};

consteval bool has_conditions(std::meta::info reflection) {
  for (auto annotation : expanded_annotations(reflection)) {
    auto type = std::meta::type_of(annotation);
    if (!std::meta::has_template_arguments(type)) continue;
    auto kind = std::meta::template_of(type);
    if (kind == ^^enabled_if || kind == ^^disabled_if) return true;
  }
  return false;
}

template <auto Suite, internal_test Test, typename T>
consteval static_test_description describe_static_test() {
  static_test_description description{describe_test<Suite, Test, T>(), Test.tags,
                                      std::meta::source_location_of(Test.test),
                                      Test.timeout_seconds, Test.repetitions};
  if constexpr (has_conditions(Test.test)) description.conditions = append_conditions<Test.test>;
  if constexpr (Test.parameterized) description.parameters = parameter_description<Test>;
  return description;
}

void append_static_cases(execution_suite& output, std::shared_ptr<void> fixture,
                         std::span<const static_test_description> descriptions,
                         bool parent_disabled, const std::vector<std::string>& inherited_tags,
                         const execution_conditions& conditions);
void append_static_case(execution_suite& output, const execution_case& prototype,
                        std::shared_ptr<void> fixture, int (*run)(void*, int), int index = -1,
                        std::string parameters = {});
void append_regular_case(execution_suite& output, execution_case&& entry,
                         std::shared_ptr<void> fixture, const discovered_test& test);
void validate_case_names(const execution_suite& suite);

int run_plan(std::vector<execution_suite> suites, const runner_options& options, int argc,
             char** argv);
