template <typename T>
void append_suite_instance(std::vector<execution_suite>& suites, std::string prefix = {},
                           std::vector<std::string> inherited_tags = {},
                           bool parent_disabled = false,
                           std::function<std::shared_ptr<fixture_state<T>>()> creator = {},
                           std::function<std::shared_ptr<fixture_state<T>>()> fresh_creator = {},
                           std::string case_name = {}, execution_conditions conditions = {}) {
  static constexpr auto discovery = get_tests<^^T>();
  static constexpr auto Suite = discovery.suite;
  static constexpr bool suite_disabled = Suite.disabled;
  append_suite_conditions<^^T>(conditions);
  static constexpr auto suite_name = Suite.name;
  static constexpr auto location = std::meta::source_location_of(^^T);
  suite_builder prepared(prefix, suite_name, case_name, location.file_name());
  auto& output = prepared.suite;
  static constexpr bool retained = Suite.lifecycle == fixture_lifecycle::shared;
  static constexpr bool nested_suites = has_nested_suites<T>();
  static constexpr bool dynamic_tests = [] {
    for (const auto& test : discovery.tests)
      if (test.dynamic) return true;
    return false;
  }();
  if constexpr (nested_suites || dynamic_tests) {
    if (!creator) creator = [] { return std::make_shared<fixture_state<T>>(); };
  }
  if constexpr (nested_suites) {
    if (!fresh_creator) fresh_creator = [] { return std::make_shared<fixture_state<T>>(); };
  }
  auto fixture = creator ? creator() : std::make_shared<fixture_state<T>>();
  fixture->retain = retained;
  auto hook_state = make_suite_hooks<Suite, T>(output.name, inherited_tags, fixture->suite_hooks);
  output.suite_hooks = hook_state;
  output.fixture_type = typeid(T);
  fixture->suite_hooks = hook_state;
  set_fixture_cleanup(output, fixture, [](void* pointer) {
    auto& state = *static_cast<fixture_state<T>*>(pointer);
    if (state.value) destroy_fixture(state);
  }, hook_state);
  static constexpr bool static_cases = [] {
    for (const auto& test : discovery.tests)
      if (test.dynamic || test.runtime_parameters) return false;
    return true;
  }();
  if constexpr (static_cases) {
    append_static_cases(output, fixture, static_descriptions<T>, parent_disabled,
                        inherited_tags, conditions);
  } else {
    template for (constexpr auto test : discovery.tests) {
      static constexpr auto described = describe_test<Suite, test, T>();
      // Keep reflection-bearing descriptors out of runtime expressions, including at -O0.
      static constexpr auto tags = test.tags;
      static constexpr auto location = std::meta::source_location_of(test.test);
      static constexpr bool disabled = test.disabled;
      static constexpr double timeout = test.timeout_seconds;
      static constexpr unsigned repetitions = test.repetitions;
      auto entry = make_execution_case(
          described, tags, location, disabled || parent_disabled, timeout, repetitions,
          inherited_tags, conditions);
      append_conditions<test.test>(entry.conditions);
      if constexpr (test.dynamic) {
        auto prototype = entry;
        std::string suite_name = output.name;
        entry.expand = [creator, prototype, suite_name, hook_state]() mutable {
          auto group = std::make_shared<factory_state<T>>();
          group->conditions = prototype.conditions;
          group->skip_reason = prototype.skip_reason;
          group->fixture = creator();
          group->fixture->suite_hooks = hook_state;
          group->fixture->retain = true;
          group->fixture->context = make_fixture_context();
          group->fixture->context->suite = suite_name;
          group->fixture->context->name = prototype.name;
          group->fixture->context->tags = prototype.tags;
          auto* previous = active_context;
          active_context = group->fixture->context.get();
          struct context_guard {
            test_context* previous;
            ~context_guard() { active_context = previous; }
          } restore{previous};
          execute_test(
              group.get(), prototype.name,
              [](void* pointer) {
                auto& state = *static_cast<factory_state<T>*>(pointer);
                current_phase = "condition";
                if (!state.skip_reason.empty()) skip(state.skip_reason);
                if (auto reason = condition_skip(state.conditions, current_test())) skip(*reason);
                begin_extensions(state.extensions);
                begin_fixture<Suite>(*state.fixture);
                current_phase = "factory";
                auto produced = invoke_factory<test>(*state.fixture->value);
                for (auto&& item : produced) state.cases.push_back(std::move(item));
                if (state.cases.empty()) throw std::logic_error("Test factory returned no cases");
                std::unordered_set<std::string> names;
                for (const auto& item : state.cases) {
                  check_case_name(item.name);
                  if (!names.insert(item.name).second)
                    throw std::logic_error("Duplicate dynamic case name: " + item.name);
                }
              },
              nullptr, nullptr, false);
          group->preparation = std::move(suite_log.testcases.back());
          suite_log.testcases.pop_back();
          auto finish = [group] {
            if (std::exchange(group->finished, true)) return;
            auto* previous = active_context;
            active_context = group->fixture->context.get();
            end_fixture<Suite>(*group->fixture, true, true);
            end_extensions(group->extensions);
            group->extensions.clear();
            group->fixture->context.reset();
            active_context = previous;
          };
          std::vector<execution_case> output;
          if (group->preparation.failed || !group->preparation.skip_entries.empty()) {
            auto failed = prototype;
            failed.finish_group = finish;
            failed.group_name = prototype.name;
            failed.discovery_failed = group->preparation.failed;
            failed.run = [group, name = prototype.name] {
              return execute_test(
                  group.get(), name,
                  [](void* p) {
                    auto& original = static_cast<factory_state<T>*>(p)->preparation;
                    auto& entry = suite_log.testcases.back();
                    entry.failures = original.failures;
                    entry.skip_entries = original.skip_entries;
                    std::cout << original.sysout;
                    std::cerr << original.syserr;
                  },
                  nullptr, nullptr, false);
            };
            output.push_back(std::move(failed));
          } else
            for (std::size_t index = 0; index < group->cases.size(); ++index) {
              auto entry = prototype;
              entry.name += "." + group->cases[index].name;
              entry.group_name = prototype.name;
              entry.finish_group = finish;
              entry.run = [group, index, name = entry.name] {
                struct action {
                  factory_state<T>* group;
                  std::size_t index;
                } body{group.get(), index};
                return execute_test(
                    &body, name,
                    [](void* p) {
                      auto& action = *static_cast<struct action*>(p);
                      if (!std::exchange(action.group->claimed, true)) {
                        std::cout << action.group->preparation.sysout;
                        std::cerr << action.group->preparation.syserr;
                      }
                      std::invoke(action.group->cases[action.index].body);
                    },
                    nullptr, nullptr, false);
              };
              output.push_back(std::move(entry));
            }
          return output;
        };
        output.cases.push_back(std::move(entry));
      } else if constexpr (test.runtime_parameters) {
        constexpr auto provider_info =
            std::meta::template_arguments_of(std::meta::type_of(test.parameterize_annotation))[0];
        auto values = std::invoke(
            std::meta::extract<typename[:std::meta::type_of(provider_info):]>(provider_info));
        if (std::ranges::empty(values)) throw std::logic_error("Test provider returned no cases");
        int index = 0;
        for (auto&& value : values) {
          auto concrete = entry;
          ++index;
          using Value = std::decay_t<decltype(value)>;
          auto owned = std::make_shared<Value>(std::forward<decltype(value)>(value));
          if constexpr (requires { owned->name; }) {
            check_case_name(owned->name);
            concrete.name += "." + owned->name;
          } else
            concrete.name += "." + std::to_string(index);
          auto name = concrete.name;
          {
            auto& arguments = [&]() -> auto& {
              if constexpr (requires { owned->values; })
                return owned->values;
              else
                return *owned;
            }();
            concrete.parameters = print_value(arguments);
            concrete.run = [fixture, owned, name] {
              return execute_fixture<Suite, T>(*fixture, name, [owned](T& object) {
                auto& args = [&]() -> auto& {
                  if constexpr (requires { owned->values; })
                    return owned->values;
                  else
                    return *owned;
                }();
                std::apply([&](auto&&... args) { object.[:test.test:](args...); }, args);
              });
            };
          }
          output.cases.push_back(std::move(concrete));
        }
      } else if constexpr (test.parameterized) {
        for (int index = 0; index < test.num_parameterizations; ++index) {
          append_static_case(output, entry, fixture, described.run, index,
                             parameter_description<test>(index));
        }
      } else {
        append_regular_case(output, std::move(entry), fixture, described);
      }
    }
  }
  if constexpr (nested_suites) {
    auto nested_prefix = output.name + ".";
    commit_suite(suites, output);
    std::vector<std::string> nested_tags = inherited_tags;
    static constexpr auto suite_labels = Suite.tags;
    for (auto label : suite_labels) nested_tags.emplace_back(label);
    template for (constexpr auto member : std::define_static_array(
                      std::meta::members_of(^^T, std::meta::access_context::unchecked()))) {
      if constexpr (std::meta::is_type(member) && std::meta::is_class_type(member)) {
        template for (constexpr auto annotation :
                      std::define_static_array(expanded_annotations(member))) {
          if constexpr (std::is_same_v<std::remove_cv_t<typename[:std::meta::type_of(annotation):]>,
                                       nested>)
            append_suite<typename[:member:]>(
                suites, nested_prefix, nested_tags, parent_disabled || suite_disabled,
                [fixture] { return nested_fixture<typename[:member:], T, Suite>(fixture); },
                [fresh_creator] {
                  return nested_fixture<typename[:member:], T, Suite>(fresh_creator());
                },
                conditions);
        }
      }
    }
  } else {
    commit_suite(suites, output);
  }
}
