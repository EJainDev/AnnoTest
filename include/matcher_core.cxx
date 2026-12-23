export module annotest:matcher_core;
import std;
import :utils;

export namespace annotest {
struct match_result {
  bool matched;
  std::string explanation;
  explicit operator bool() const { return matched; }
};
template <typename F>
struct matcher {
  F predicate;
  std::string description;
  template <typename T>
  match_result operator()(const T& value) const {
    auto result = std::invoke(predicate, value);
    if constexpr (std::same_as<decltype(result), match_result>)
      return result;
    else
      return {static_cast<bool>(result), description};
  }
};
template <typename F>
auto satisfies(F predicate, std::string description = "predicate satisfied") {
  return matcher<F>{std::move(predicate), std::move(description)};
}
template <typename T>
auto eq(T expected) {
  return satisfies(
      [expected = std::move(expected)](const auto& actual) {
        return match_result{static_cast<bool>(actual == expected),
                            "Expected " + print_value(expected) + ", got " + print_value(actual) +
                                difference(expected, actual)};
      },
      "equal");
}
template <typename T>
auto ne(T value) {
  return satisfies([value = std::move(value)](const auto& actual) { return actual != value; },
                   "not equal");
}
template <typename T>
auto lt(T value) {
  return satisfies([value = std::move(value)](const auto& actual) { return actual < value; },
                   "less than");
}
template <typename T>
auto le(T value) {
  return satisfies([value = std::move(value)](const auto& actual) { return actual <= value; },
                   "less than or equal");
}
template <typename T>
auto gt(T value) {
  return satisfies([value = std::move(value)](const auto& actual) { return actual > value; },
                   "greater than");
}
template <typename T>
auto ge(T value) {
  return satisfies([value = std::move(value)](const auto& actual) { return actual >= value; },
                   "greater than or equal");
}
inline auto anything() {
  return satisfies([](const auto&) { return true; }, "any value");
}
inline auto is_null() {
  return satisfies([](const auto& p) { return p == nullptr; }, "null pointer");
}
inline auto not_null() {
  return satisfies([](const auto& p) { return p != nullptr; }, "non-null pointer");
}
inline auto is_true() {
  return satisfies([](const auto& p) { return static_cast<bool>(p); }, "true");
}
inline auto is_false() {
  return satisfies([](const auto& p) { return !static_cast<bool>(p); }, "false");
}
inline auto is_empty() {
  return satisfies([](const auto& p) { return std::ranges::empty(p); }, "empty");
}
template <typename M>
auto negate(M inner) {
  return satisfies([inner = std::move(inner)](const auto& value) { return !inner(value).matched; },
                   "negated matcher");
}
template <typename... Ms>
auto all_of(Ms... inners) {
  return satisfies(
      [inners = std::tuple{std::move(inners)...}](const auto& value) {
        match_result result{true, {}};
        std::apply(
            [&](const auto&... m) {
              (([&] {
                 if (result.matched) {
                   auto r = m(value);
                   if (!r.matched) result = r;
                 }
               }()),
               ...);
            },
            inners);
        return result;
      },
      "all matchers");
}
template <typename... Ms>
auto any_of(Ms... inners) {
  return satisfies(
      [inners = std::tuple{std::move(inners)...}](const auto& value) {
        bool matched = false;
        std::string detail;
        std::apply(
            [&](const auto&... m) {
              (([&] {
                 if (!matched) {
                   auto r = m(value);
                   matched = r.matched;
                   if (!matched) detail += r.explanation + "; ";
                 }
               }()),
               ...);
            },
            inners);
        return match_result{matched, detail};
      },
      "any matcher");
}
}  // namespace annotest
