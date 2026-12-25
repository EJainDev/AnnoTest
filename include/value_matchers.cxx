export module annotest:value_matchers;
import std;
import :utils;
import :matcher_core;
import :exceptions;

export namespace annotest {
template <typename Member, typename M>
auto field(Member member, M inner) {
  return satisfies([member, inner = std::move(inner)](
                       const auto& object) { return inner(std::invoke(member, object)); },
                   "field/property matches");
}
template <typename Member, typename M>
auto property(Member member, M inner) {
  return field(member, std::move(inner));
}
template <typename M>
auto pointee(M inner) {
  return satisfies([inner = std::move(inner)](
                       const auto& pointer) { return pointer && inner(*pointer).matched; },
                   "pointee matches");
}
template <typename M>
auto optional_value(M inner) {
  return satisfies(
      [inner = std::move(inner)](const auto& value) { return value && inner(*value).matched; },
      "optional value matches");
}
template <typename T, typename M>
auto variant_with(M inner) {
  return satisfies(
      [inner = std::move(inner)](const auto& value) {
        auto p = std::get_if<T>(&value);
        return p && inner(*p).matched;
      },
      "variant alternative matches");
}
template <typename T>
auto near(T expected, T absolute, T relative = T{}) {
  if (absolute < T{} || relative < T{}) throw std::invalid_argument("Negative numeric tolerance");
  return satisfies(
      [=](auto value) {
        if constexpr (std::integral<T> && std::integral<decltype(value)>) {
          // A distance is at most twice the larger magnitude. A factor of
          // one suffices exactly when the operands don't straddle zero.
          return within_tolerance(value, expected, absolute) || relative > 1 ||
                 (relative == 1 && (value == 0 || expected == 0 || (value < 0) == (expected < 0)));
        } else {
          using Number = std::common_type_t<T, decltype(value)>;
          Number a = value, b = expected;
          if (a == b) return true;
          if (!std::isfinite(a) || !std::isfinite(b)) return false;
          auto difference = std::abs(a - b);
          auto scale = std::max(std::abs(a), std::abs(b));
          if (difference <= absolute) return true;
          // Avoid accepting infinity <= infinity when both operations overflow.
          if (std::isinf(difference))
            return std::abs(a / scale - b / scale) <= relative;
          return difference <= relative * scale;
        }
      },
      "within numeric tolerance");
}
template <std::floating_point T>
auto ulp_near(T expected, unsigned distance = 4) {
  return satisfies(
      [=](T value) {
        if (value == expected) return true;
        if (!std::isfinite(value) || !std::isfinite(expected)) return false;
        T cursor = expected;
        for (unsigned i = 0; i < distance; ++i) {
          cursor = std::nextafter(cursor, value);
          if (cursor == value) return true;
        }
        return false;
      },
      "within ULP distance");
}
inline auto is_nan() {
  return satisfies([](auto value) { return std::isnan(value); }, "NaN");
}
template <typename E>
auto throws() {
  return satisfies(
      [](const auto& callable) {
        try {
          std::invoke(callable);
        } catch (const skip_error&) {
          throw;
        } catch (const E&) {
          return true;
        } catch (...) {
          return false;
        }
        return false;
      },
      "throws expected exception");
}
template <typename E, typename M>
auto throws(M inner) {
  return satisfies(
      [inner = std::move(inner)](const auto& callable) {
        try {
          std::invoke(callable);
        } catch (const skip_error&) {
          throw;
        } catch (const E& e) {
          return inner(e).matched;
        } catch (...) {
          return false;
        }
        return false;
      },
      "exception matches");
}
inline auto does_not_throw() {
  return satisfies(
      [](const auto& callable) {
        try {
          std::invoke(callable);
          return true;
        } catch (const skip_error&) {
          throw;
        } catch (...) {
          return false;
        }
      },
      "does not throw");
}
}  // namespace annotest
