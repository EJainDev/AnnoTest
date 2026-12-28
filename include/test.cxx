module;
#ifdef __clang__
#include <meta>
#endif
export module annotest;

export import :sources;
export import :matchers;
export import :contracts;
export import :diagnostics;
export import :exceptions;
export import :asserts;
export import :expects;
export import :death_test;
export import :posix;
export import :utils;
export import :structs;
export import :logger;

export import std;

namespace annotest {
inline bool brief_output = false;
inline bool capture_output = true;

// clang-format off
// Build the plan in dependency order, from reflected methods to complete suites.
#include "detail/discovery.inc"
#include "detail/extended_discovery.inc"
#include "detail/fixtures.inc"
#include "detail/parameters.inc"
#include "detail/execution_plan.inc"
#include "detail/suite_hooks.inc"
#include "detail/suite_builder.inc"
#include "detail/suite_parameters.inc"
// clang-format on

struct registered_case {
  std::string suite, file;
  std::function<execution_case()> create;
  std::function<std::shared_ptr<suite_hook_state>()> create_suite_hooks;
  std::type_index fixture_type = typeid(void);
};
inline std::vector<registered_case> registered_cases;
export inline void clear_registered_tests() { registered_cases.clear(); }
void register_callback(std::string suite, std::string name, std::vector<std::string> tags,
                       std::source_location location, std::shared_ptr<void> body,
                       test_callback invoke);

export template <typename Body>
  requires std::invocable<Body&>
void register_test(std::string suite, std::string name, Body body,
                   std::vector<std::string> tags = {},
                   std::source_location location = std::source_location::current()) {
  check_case_name(suite);
  check_case_name(name);
  register_callback(std::move(suite), std::move(name), std::move(tags), location,
                    std::make_shared<Body>(std::move(body)),
                    [](void* p) { std::invoke(*static_cast<Body*>(p)); });
}
export template <typename Fixture, typename Factory, typename Body>
void register_test(std::string suite, std::string name, Factory factory, Body body,
                   std::vector<std::string> tags = {},
                   std::source_location location = std::source_location::current()) {
  check_case_name(suite);
  check_case_name(name);
  auto shared_factory = std::make_shared<Factory>(std::move(factory));
  auto shared_body = std::make_shared<Body>(std::move(body));
  registered_cases.push_back(
      {suite, location.file_name(),
       [name, shared_factory, shared_body, tags, location] {
         static constexpr auto description = get_tests<^^Fixture>();
         auto state = std::make_shared<fixture_state<Fixture>>();
         state->construct = [shared_factory](test_context& context) {
           if constexpr (std::is_invocable_v<Factory&, test_context&>)
             return std::invoke(*shared_factory, context);
           else
             return std::invoke(*shared_factory);
         };
         execution_case result{.name = name,
                               .base_name = name,
                               .file = location.file_name(),
                               .line = location.line(),
                               .tags = tags};
         result.set_suite_hooks = [state](std::shared_ptr<suite_hook_state> hooks) {
           state->suite_hooks = std::move(hooks);
         };
         result.run = [name, state, shared_body] {
           return execute_fixture<description.suite, Fixture>(
               *state, name,
               [shared_body](Fixture& fixture) { std::invoke(*shared_body, fixture); });
         };
         return result;
       },
       [suite, tags] {
         static constexpr auto description = get_tests<^^Fixture>();
         return make_suite_hooks<description.suite, Fixture>(suite, tags);
       },
       typeid(Fixture)});
}
void append_registered_tests(std::vector<execution_suite>& suites);
int report_runner_error(const std::exception& error);

export int run_registered_tests(int argc, char** argv);

int run_with_suites(int argc, char** argv, void (*discover)(std::vector<execution_suite>&));

// Keep the owning containers and callback wrappers in the runtime for ordinary
// top-level fixtures. Nested suites, factories and suite policies need the
// full builder, including inherited conditions and custom creators.
void append_static_root(std::vector<execution_suite>& suites, std::string_view name,
                        std::string_view file, const std::type_info& type,
                        std::span<const static_test_description> descriptions,
                        void* fixture, test_callback dispose);

template <typename T>
consteval bool is_static_root() {
  if (!std::meta::annotations_of(^^T).empty() ||
      !std::meta::bases_of(^^T, std::meta::access_context::unchecked()).empty() ||
      has_nested_suites<T>()) return false;
  constexpr auto discovery = get_tests<^^T>();
  if (discovery.suite.before_all_hooks.size || discovery.suite.after_all_hooks.size) return false;
  for (const auto& test : discovery.tests)
    if (test.dynamic || test.runtime_parameters) return false;
  return true;
}

template <typename T>
void append_root(std::vector<execution_suite>& suites) {
  if constexpr (is_static_root<T>()) {
    static constexpr auto name = get_tests<^^T>().suite.name;
    static constexpr auto location = std::meta::source_location_of(^^T);
    static constexpr auto suite = get_tests<^^T>().suite;
    if constexpr (basic_annotations<^^T> && !suite.before_hooks.size &&
                  !suite.after_hooks.size && std::is_default_constructible_v<T> &&
                  !std::is_constructible_v<T, test_context&>) {
      append_static_root(suites, name, location.file_name(), typeid(T),
                         static_descriptions<T, true>,
                         new plain_fixture{[]() -> void* { return new T(); },
                                           [](void* p) { delete static_cast<T*>(p); }},
                         [](void* p) { delete static_cast<plain_fixture*>(p); });
    } else {
      append_static_root(suites, name, location.file_name(),
                         typeid(T), static_descriptions<T>, new fixture_state<T>{},
                         [](void* state) { delete static_cast<fixture_state<T>*>(state); });
    }
  } else {
    append_suite<T>(suites);
  }
}

export template <typename... Ts>
  requires(sizeof...(Ts) > 0 && (std::is_class_v<Ts> && ...))
int run_tests(int argc, char** argv) {
  return run_with_suites(argc, argv, [](std::vector<execution_suite>& suites) {
    (append_root<Ts>(suites), ...);
  });
}

}  // namespace annotest
