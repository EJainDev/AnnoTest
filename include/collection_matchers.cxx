export module annotest:collection_matchers;
import std;
import :utils;
import :matcher_core;

export namespace annotest {
inline auto starts_with(std::string prefix) {
  return satisfies([prefix = std::move(prefix)](
                       const auto& value) { return std::string_view(value).starts_with(prefix); },
                   "starts with prefix");
}
inline auto ends_with(std::string suffix) {
  return satisfies([suffix = std::move(suffix)](
                       const auto& value) { return std::string_view(value).ends_with(suffix); },
                   "ends with suffix");
}
inline auto has_substr(std::string text) {
  return satisfies(
      [text = std::move(text)](const auto& value) {
        return std::string_view(value).find(text) != std::string_view::npos;
      },
      "contains substring");
}
inline auto matches_regex(std::string pattern) {
  return satisfies(
      [pattern = std::regex(pattern)](const auto& value) {
        auto text = std::string(value);
        return std::regex_match(text, pattern);
      },
      "matches regex");
}
inline auto contains_regex(std::string pattern) {
  return satisfies(
      [pattern = std::regex(pattern)](const auto& value) {
        auto text = std::string(value);
        return std::regex_search(text, pattern);
      },
      "contains regex");
}
template <typename M>
auto contains(M inner) {
  return satisfies(
      [inner = std::move(inner)](const auto& values) {
        return std::ranges::any_of(values, [&](const auto& value) { return inner(value).matched; });
      },
      "contains matching element");
}
template <typename M>
auto each(M inner) {
  return satisfies(
      [inner = std::move(inner)](const auto& values) {
        std::size_t index = 0;
        for (const auto& value : values) {
          auto result = inner(value);
          if (!result.matched)
            return match_result{false, std::format("Element {}: {}", index, result.explanation)};
          ++index;
        }
        return match_result{true, {}};
      },
      "each element matches");
}
template <typename M>
auto size_is(M inner) {
  return satisfies(
      [inner = std::move(inner)](const auto& values) { return inner(std::ranges::size(values)); },
      "size matches");
}
template <typename... Ms>
auto elements_are(Ms... inners) {
  return satisfies(
      [inners = std::tuple{std::move(inners)...}](const auto& values) {
        auto it = std::ranges::begin(values), end = std::ranges::end(values);
        std::size_t index = 0;
        match_result result{true, {}};
        std::apply(
            [&](const auto&... m) {
              (([&] {
                 if (!result.matched) return;
                 if (it == end) {
                   result = {false, "Missing element at index " + std::to_string(index)};
                   return;
                 }
                 auto item = m(*it++);
                 if (!item.matched)
                   result = {false, std::format("Element {}: {}", index, item.explanation)};
                 ++index;
               }()),
               ...);
            },
            inners);
        if (result.matched && it != end) result = {false, "Unexpected extra elements"};
        return result;
      },
      "ordered elements match");
}
template <typename... Ms>
auto unordered_elements_are(Ms... inners) {
  return satisfies(
      [inners = std::tuple{std::move(inners)...}](const auto& values) {
        constexpr auto n = sizeof...(Ms);
        std::vector<std::vector<bool>> edges;
        for (const auto& value : values) {
          std::vector<bool> row;
          std::apply([&](const auto&... m) { (row.push_back(m(value).matched), ...); }, inners);
          edges.push_back(std::move(row));
        }
        if (edges.size() != n) return false;
        std::vector<int> owner(n, -1);
        std::function<bool(int, std::vector<bool>&)> augment = [&](int item,
                                                                   std::vector<bool>& seen) {
          for (std::size_t j = 0; j < n; ++j)
            if (edges[item][j] && !seen[j]) {
              seen[j] = true;
              if (owner[j] < 0 || augment(owner[j], seen)) {
                owner[j] = item;
                return true;
              }
            }
          return false;
        };
        for (std::size_t i = 0; i < n; ++i) {
          std::vector<bool> seen(n, false);
          if (!augment(i, seen)) return false;
        }
        return true;
      },
      "unordered elements match one-to-one");
}
}  // namespace annotest
