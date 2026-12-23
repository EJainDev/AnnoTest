export module annotest:matchers;
import std;
import :utils;
import :asserts;
import :expects;
import :logger;
import :exceptions;

export import :matcher_core;
export import :collection_matchers;
export import :value_matchers;

export namespace annotest {
inline std::string matcher_diagnostic(std::string_view explanation, std::string_view message) {
  std::string result = "Matcher failed: " + std::string(explanation);
  if (!message.empty()) result += "\n" + std::string(message);
  return result;
}
template <typename T, typename M>
void assert_that(const T& value, const M& match, std::string_view message = {},
                 std::source_location location = std::source_location::current()) {
  auto result = match(value);
  if (!result.matched) add_failure(matcher_diagnostic(result.explanation, message), location);
}
template <typename T, typename M>
void expect_that(const T& value, const M& match, std::string_view message = {},
                 std::source_location location = std::source_location::current()) {
  auto result = match(value);
  if (!result.matched)
    add_failure_expect(matcher_diagnostic(result.explanation, message), location);
}
inline void fail(std::string_view message = "Explicit failure",
                 std::source_location location = std::source_location::current()) {
  add_failure(message, location);
}
inline void add_failure_message(std::string_view message,
                                std::source_location location = std::source_location::current()) {
  add_failure_expect(message, location);
}
inline void assert_no_throw(auto callable,
                            std::source_location location = std::source_location::current()) {
  auto result = does_not_throw()(callable);
  if (!result.matched) add_failure("Unexpected exception", location);
}
inline void expect_no_throw(auto callable,
                            std::source_location location = std::source_location::current()) {
  auto result = does_not_throw()(callable);
  if (!result.matched) add_failure_expect("Unexpected exception", location);
}
template <typename F>
void expect_failure(F&& callable, failure_types type, std::string_view substring = {},
                    std::source_location location = std::source_location::current()) {
  auto failures = capture_failures(std::forward<F>(callable));
  if (!std::ranges::any_of(failures, [&](const auto& f) {
        return f.type == type && f.message.find(substring) != std::string::npos;
      }))
    add_failure_expect("Expected assertion failure was not produced", location);
}
template <typename F>
void assert_failure(F&& callable, failure_types type, std::string_view substring = {},
                    std::source_location location = std::source_location::current()) {
  auto failures = capture_failures(std::forward<F>(callable));
  if (!std::ranges::any_of(failures, [&](const auto& f) {
        return f.type == type && f.message.find(substring) != std::string::npos;
      }))
    add_failure("Expected assertion failure was not produced", location);
}
template <typename F>
void expect_no_fatal_failure(F&& callable,
                             std::source_location location = std::source_location::current()) {
  bool failed = false;
  try {
    std::invoke(std::forward<F>(callable));
  } catch (const assertion_error&) {
    failed = true;
  }
  if (failed) add_failure_expect("Unexpected fatal assertion failure", location);
}
template <typename F>
void assert_no_fatal_failure(F&& callable,
                             std::source_location location = std::source_location::current()) {
  bool failed = false;
  try {
    std::invoke(std::forward<F>(callable));
  } catch (const assertion_error&) {
    failed = true;
  }
  if (failed) add_failure("Unexpected fatal assertion failure", location);
}
template <typename F>
void assert_no_throw(F&& callable, std::string_view message,
                     std::source_location location = std::source_location::current()) {
  scoped_message context{std::string(message), location};
  assert_no_throw(std::forward<F>(callable), location);
}
template <typename F>
void expect_no_throw(F&& callable, std::string_view message,
                     std::source_location location = std::source_location::current()) {
  scoped_message context{std::string(message), location};
  expect_no_throw(std::forward<F>(callable), location);
}

inline void run_assertion_block(const std::function<void()>& block) {
  try {
    block();
  } catch (const skip_error&) {
    throw;
  } catch (const assertion_error& error) {
    if (!error.recorded())
      suite_log.add_failure(
          {failure_types::assertion, error.message(), {.message = error.message()}});
  } catch (const std::exception& error) {
    auto message = "Grouped assertion: " + std::string(error.what());
    suite_log.add_failure({failure_types::uncaught_exception, message, {.message = message}});
  } catch (...) {
    const std::string message = "Grouped assertion: unknown exception";
    suite_log.add_failure({failure_types::unknown, message, {.message = message}});
  }
}
template <typename... Fs>
bool run_assertion_group(std::string_view name, Fs&&... blocks) {
  scoped_trace trace("Assertion group: " + std::string(name));
  auto before = active_failure_count();
  // The wrapper borrows each callable for this synchronous invocation, so
  // move-only blocks work without duplicating exception dispatch per type.
  (run_assertion_block([&] { std::invoke(std::forward<Fs>(blocks)); }), ...);
  return active_failure_count() != before;
}
template <typename... Fs>
  requires(std::invocable<Fs> && ...)
void assert_all(std::string_view name, Fs&&... blocks) {
  if (run_assertion_group(name, std::forward<Fs>(blocks)...))
    throw assertion_error{"Grouped assertions failed", true};
}
template <typename... Fs>
  requires(std::invocable<Fs> && ...)
void assert_all(Fs&&... blocks) {
  assert_all("", std::forward<Fs>(blocks)...);
}
template <typename... Fs>
  requires(std::invocable<Fs> && ...)
void expect_all(std::string_view name, Fs&&... blocks) {
  run_assertion_group(name, std::forward<Fs>(blocks)...);
}
template <typename... Fs>
  requires(std::invocable<Fs> && ...)
void expect_all(Fs&&... blocks) {
  expect_all("", std::forward<Fs>(blocks)...);
}
}  // namespace annotest
