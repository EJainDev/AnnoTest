#if ANNOTEST_HAS_CONTRACTS
#include <annotest_contract.h>
#else
import annotest;
import std;
#endif

#ifdef MIXED_TUPLE
import structural_tuple;
#endif

using namespace annotest;

#if ANNOTEST_HAS_CONTRACTS
int positive(int value) pre(value > 0) { return value; }
#endif

struct ConsumerTests {
  inline static bool ready = false;
  [[= before_all{}]] static void setup(test_context& context) {
    ready = true;
    assert_true(std::filesystem::exists(context.temp_dir()));
  }
  [[= after_all{}]] static void cleanup() { assert_true(std::exchange(ready, false)); }
  [[= test<"death check with spaces">{}]] void death() {
    assert_death([] { std::_Exit(7); });
  }
  [[= test{}]] void arithmetic() {
    assert_true(ready);
    assert_equal(4, 2 + 2);
  }
  [[= test{}]] void public_matchers_and_failure_capture() {
    assert_true(ready);
    assert_near(0u, 1u, 1u);
    auto boolean_failures = capture_failures([] {
      expect_true(false);
      expect_false(true);
    });
    assert_equal(2u, boolean_failures.size());
    assert_equal(std::string("Expectation failed: expected true, got false for false"),
                 boolean_failures.at(0).message);
    assert_equal(std::string("Expectation failed: expected false, got true for true"),
                 boolean_failures.at(1).message);
    auto bool_with_message = capture_failures([] {
      expect_true(true, "not printed");
      expect_false(false, "not printed either");
      expect_true(false, "retained context");
    });
    assert_equal(1u, bool_with_message.size());
    assert_that(bool_with_message.front().message, has_substr("retained context"));
    auto assert_bool = capture_failures([] { assert_false(true, "assert context"); });
    assert_equal(1u, assert_bool.size());
    assert_that(assert_bool.front().message, has_substr("assert context"));
    assert_that(std::vector{1, 2}, unordered_elements_are(gt(0), eq(1)));
    auto failures = capture_failures([] {
      expect_near(1u, 3u, 1u, "outside tolerance");
      assert_that(3, eq(2));
    });
    assert_equal(2u, failures.size());
    assert_equal(failure_types::expectation, failures.front().type);
    assert_that(failures.front().message, has_substr("outside tolerance"));
    assert_equal(failure_types::assertion, failures.back().type);
  }

#if ANNOTEST_HAS_CONTRACTS
  [[= test<"contract handler">{}]] void contract_handler() {
    assert_equal(-1, assert_contract_violation([] { return positive(-1); }));
    expect_no_contract_violation([] { return positive(3); });
  }
#endif

  [[ = test{}, = parameterize{parameters(2, 4),
                              parameters(3, 6)} ]] void parameters_work(int input, int expected) {
#ifdef MIXED_TUPLE
    auto [left, right] = structural_tuple::tuple{input, expected};
    assert_equal(right, left + left);
    static_assert(std::same_as<decltype(parameters(2, 4).params), structural_tuple::tuple<int, int>>);
#else
    assert_equal(expected, input + input);
#endif
  }
};

int main(int argc, char** argv) { return run_tests<ConsumerTests>(argc, argv); }
