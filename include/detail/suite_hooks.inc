template <typename Child, typename Parent, auto ParentSuite>
std::shared_ptr<fixture_state<Child>> nested_fixture(
    std::shared_ptr<fixture_state<Parent>> parent) {
  static constexpr auto child_suite = get_tests<^^Child>().suite;
  // A retained child may keep Parent& (including through its destructor).
  // Keeping the parent's state alive does not keep its per-test value alive.
  if constexpr (child_suite.lifecycle == fixture_lifecycle::shared &&
                ParentSuite.lifecycle != fixture_lifecycle::shared)
    throw std::logic_error("Shared nested fixtures require a shared enclosing fixture");
  auto child = std::make_shared<fixture_state<Child>>();
  child->suite_hooks = parent->suite_hooks;
  child->parent_before = [parent] { begin_fixture<ParentSuite>(*parent); };
  child->parent_after = [parent] { end_fixture<ParentSuite>(*parent); };
  child->construct = [parent](test_context& context) -> std::unique_ptr<Child> {
    if constexpr (std::is_constructible_v<Child, Parent&, test_context&>)
      return std::make_unique<Child>(*parent->value, context);
    else if constexpr (std::is_constructible_v<Child, Parent&>)
      return std::make_unique<Child>(*parent->value);
    else if constexpr (std::is_constructible_v<Child, test_context&>)
      return std::make_unique<Child>(context);
    else
      return std::make_unique<Child>();
  };
  return child;
}

void begin_extensions(std::vector<std::shared_ptr<test_listener>>& entered);
void end_extensions(std::span<const std::shared_ptr<test_listener>> entered);

template <auto Test, typename T>
auto invoke_factory(T& object) {
  constexpr auto provider_info =
      std::meta::template_arguments_of(std::meta::type_of(Test.parameterize_annotation))[0];
  constexpr auto provider =
      std::meta::extract<typename[:std::meta::type_of(provider_info):]>(provider_info);
  if constexpr (std::is_null_pointer_v<decltype(provider)>) {
    if constexpr (requires { object.[:Test.test:](); })
      return object.[:Test.test:]();
    else
      return object.[:Test.test:](current_test());
  } else if constexpr (std::is_member_function_pointer_v<decltype(provider)>) {
    if constexpr (std::is_invocable_v<decltype(provider), T&>)
      return std::invoke(provider, object);
    else
      return std::invoke(provider, object, current_test());
  } else
    return std::invoke(provider);
}

template <typename T>
struct factory_state {
  std::shared_ptr<fixture_state<T>> fixture;
  std::vector<dynamic_case> cases;
  std::vector<std::shared_ptr<test_listener>> extensions;
  test_xml_log preparation;
  bool claimed = false, finished = false;
  execution_conditions conditions;
  std::string skip_reason;
};

void check_case_name(std::string_view name);

template <typename T>
void append_suite(std::vector<execution_suite>&, std::string = {}, std::vector<std::string> = {},
                  bool = false, std::function<std::shared_ptr<fixture_state<T>>()> = {},
                  std::function<std::shared_ptr<fixture_state<T>>()> = {},
                  execution_conditions = {});

std::shared_ptr<suite_hook_state> make_suite_hooks_runtime(
    const std::string& name, const std::vector<std::string>& tags,
    std::shared_ptr<suite_hook_state> parent,
    static_tags labels, bool has_hooks, void (*before)(), void (*after)());

template <auto Suite, typename T>
std::shared_ptr<suite_hook_state> make_suite_hooks(const std::string& name,
                                                   const std::vector<std::string>& tags,
                                                   std::shared_ptr<suite_hook_state> parent = {}) {
  static constexpr bool has_suite_hooks =
      Suite.before_all_hooks.size > 0 || Suite.after_all_hooks.size > 0;
  auto before = +[] {
    static constexpr auto hooks = Suite.before_all_hooks;
    static constexpr auto indices = std::make_index_sequence<hooks.size>{};
    template for (constexpr auto i : indices) {
      current_phase = "before_all";
      invoke_test_method<hooks.data[i], T>(nullptr);
    }
  };
  auto after = +[] {
    static constexpr auto hooks = Suite.after_all_hooks;
    static constexpr auto indices = std::make_index_sequence<hooks.size>{};
    template for (constexpr auto i : indices) {
      current_phase = "after_all";
      try {
        invoke_test_method<hooks.data[hooks.size - 1 - i], T>(nullptr);
      } catch (...) {
        record_exception(current_phase);
      }
    }
  };
  static constexpr auto labels = Suite.tags;
  return make_suite_hooks_runtime(name, tags, std::move(parent), labels,
                                  has_suite_hooks, before, after);
}

template <typename T>
consteval bool has_nested_suites() {
  for (auto member : std::meta::members_of(^^T, std::meta::access_context::unchecked())) {
    if (!std::meta::is_type(member) || !std::meta::is_class_type(member)) continue;
    for (auto annotation : expanded_annotations(member))
      if (std::meta::remove_cv(std::meta::type_of(annotation)) == ^^nested) return true;
  }
  return false;
}

// Plain roots do not need a retained fixture, factory or inherited hooks.
// Keep fixture construction inside the execution boundary.
struct plain_fixture {
  void* (*create)();
  test_callback destroy;
};
int execute_plain_fixture(void*, std::string_view, test_callback);

template <typename T, bool Plain = false>
inline constexpr auto static_descriptions = [] {
  static constexpr auto discovery = get_tests<^^T>();
  std::array<static_test_description, discovery.tests.size()> result{};
  std::size_t index = 0;
  if constexpr (basic_annotations<^^T>) {
    // Basic discovery has already checked the signatures. Only the method
    // pointer varies by test, so avoid instantiating the full descriptor as
    // a template argument for each member.
    template for (constexpr auto& test : discovery.tests) {
      result[index++].test.body = invoke_test_method<test.test, T>;
    }
    index = 0;
    for (const auto& test : discovery.tests) {
      auto& entry = result[index++];
      entry.test.name = test.name;
      entry.test.disabled = test.disabled;
      if constexpr (Plain)
        entry.test.execute = execute_plain_fixture;
      else
        entry.test.execute = execute_discovered_test<discovery.suite, T>;
      entry.location = std::meta::source_location_of(test.test);
      entry.repetitions = test.repetitions;
    }
  } else {
    template for (constexpr auto test : discovery.tests) {
      result[index++] = describe_static_test<discovery.suite, test, T>();
    }
  }
  return result;
}();
