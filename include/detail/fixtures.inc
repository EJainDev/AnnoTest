// Expand an actual range. Older libc++ treats integer_sequence as an empty aggregate.
template <std::size_t N>
consteval auto expansion_indices() {
  std::array<std::size_t, N> result{};
  for (std::size_t i = 0; i < N; ++i) result[i] = i;
  return result;
}

using test_callback = void (*)(void*);

int execute_test(void* context, std::string_view name, test_callback test, test_callback before,
                 test_callback after, bool extensions = true);
void record_exception(const std::string& phase);
int execute_cleanup(std::string_view name, std::function<void()> cleanup);

template <auto Method, typename T>
void invoke_test_method(void* context) {
  if constexpr (!requires(T& value) { value.[:Method:](); })
    static_cast<T*>(context)->[:Method:](current_test());
  else
    static_cast<T*>(context)->[:Method:]();
}

struct suite_hook_state {
  std::shared_ptr<suite_hook_state> parent;
  std::function<void()> before, after;
  test_context context;
  test_xml_log preparation;
  bool entered = false, finished = false, claimed = false, has_hooks = false;
};
void ensure_suite_hooks(const std::shared_ptr<suite_hook_state>& state);
void finish_suite_hooks(const std::shared_ptr<suite_hook_state>& state);

void delete_fixture_context(test_context* context) noexcept;
using fixture_context = std::unique_ptr<test_context, decltype(&delete_fixture_context)>;
fixture_context make_fixture_context();

template <typename T>
struct fixture_state {
  std::shared_ptr<suite_hook_state> suite_hooks;
  std::unique_ptr<T> value;
  fixture_context context{nullptr, delete_fixture_context};
  std::function<std::unique_ptr<T>(test_context&)> construct;
  std::function<void()> parent_before, parent_after;
  bool parent_entered = false;
  bool retain = false;
};

void copy_context(test_context& target, const test_context& source);

template <typename T>
void destroy_fixture(fixture_state<T>& fixture, bool preserve_context = false) {
  current_phase = "destructor";
  // Release before delete so a noexcept(false) destructor is reported rather than
  // being invoked through unique_ptr's noexcept destructor/reset.
  auto* value = fixture.value.release();
  try {
    delete value;
  } catch (...) {
    record_exception(current_phase);
  }
  if (!preserve_context) fixture.context.reset();
}

template <auto Suite, typename T>
void begin_fixture(fixture_state<T>& fixture) {
  ensure_suite_hooks(fixture.suite_hooks);
  if (fixture.parent_before) {
    fixture.parent_entered = true;
    fixture.parent_before();
  }
  if (!fixture.context) fixture.context = make_fixture_context();
  copy_context(*fixture.context, current_test());
  current_phase = "constructor";
  if (!fixture.value) {
    if (fixture.construct)
      fixture.value = fixture.construct(*fixture.context);
    else if constexpr (std::is_constructible_v<T, test_context&>)
      fixture.value = std::make_unique<T>(*fixture.context);
    else if constexpr (std::is_default_constructible_v<T>)
      fixture.value = std::make_unique<T>();
    else
      throw std::logic_error("Fixture requires an enclosing fixture constructor");
    if (!fixture.value) throw std::logic_error("Fixture factory returned null");
  }
  current_phase = "before_each";
  static constexpr auto hooks = Suite.before_hooks;
  static constexpr auto indices = expansion_indices<hooks.size>();
  template for (constexpr auto i : indices) {
    static constexpr auto method = hooks.data[i];
    invoke_test_method<method, T>(fixture.value.get());
  }
}

template <auto Suite, typename T>
void end_fixture(fixture_state<T>& fixture, bool force = false, bool preserve_context = false) {
  if (fixture.value) {
    static constexpr auto hooks = Suite.after_hooks;
    static constexpr auto indices = expansion_indices<hooks.size>();
    template for (constexpr auto i : indices) {
      static constexpr auto method = hooks.data[hooks.size - 1 - i];
      current_phase = "after_each";
      try {
        invoke_test_method<method, T>(fixture.value.get());
      } catch (...) {
        record_exception(current_phase);
      }
    }
    if (force || !fixture.retain) destroy_fixture(fixture, preserve_context);
  }
  if (fixture.parent_entered) {
    fixture.parent_entered = false;
    fixture.parent_after();
  }
}

template <auto Suite, typename T>
int execute_fixture(fixture_state<T>& fixture, std::string_view name,
                    std::function<void(T&)> body) {
  struct callbacks {
    fixture_state<T>* fixture;
    std::function<void(T&)> body;
  } actions{&fixture, std::move(body)};
  return execute_test(
      &actions, name,
      [](void* p) {
        auto& a = *static_cast<callbacks*>(p);
        a.body(*a.fixture->value);
      },
      [](void* p) { begin_fixture<Suite>(*static_cast<callbacks*>(p)->fixture); },
      [](void* p) { end_fixture<Suite>(*static_cast<callbacks*>(p)->fixture); });
}

// Static test bodies need only a function pointer. Keep the fixture callbacks
// shared per suite instead of instantiating std::function for every method/case.
template <auto Suite, typename T>
int execute_static_fixture(fixture_state<T>& fixture, std::string_view name, test_callback body) {
  struct callbacks {
    fixture_state<T>* fixture;
    test_callback body;
  } actions{&fixture, body};
  return execute_test(
      &actions, name,
      [](void* p) {
        auto& a = *static_cast<callbacks*>(p);
        a.body(a.fixture->value.get());
      },
      [](void* p) { begin_fixture<Suite>(*static_cast<callbacks*>(p)->fixture); },
      [](void* p) { end_fixture<Suite>(*static_cast<callbacks*>(p)->fixture); });
}

template <auto Suite, auto Test, typename T>
int run_test(fixture_state<T>& fixture, std::string_view name) {
  return execute_static_fixture<Suite>(fixture, name, invoke_test_method<Test, T>);
}
