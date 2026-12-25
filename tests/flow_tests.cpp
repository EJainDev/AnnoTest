import annotest;
import std;
using namespace annotest;

void trace(std::string_view event) {
  std::println("event {}", event);
}

struct Flow {
  int state = 0;
  [[= before_each{}]] void setup() {
    trace("setup");
    assert_equal(0, state++);
    auto name = current_test().name;
    if (name == "SetupFails") assert_true(false);
    if (name == "SetupSkips") skip("missing device");
  }
  [[= after_each{}]] void cleanup() {
    trace("teardown");
    if (current_test().name == "CleanupFails") expect_true(false);
  }
  [[= test{}]] void Pass() {
    trace("pass");
    assert_equal(1, state);
    assert_near(1.0, 1.125, 0.125);
  }
  [[= test{}]] void Nonfatal() {
    trace("nonfatal");
    expect_equal(1, 2);
    trace("continued");
    expect_false(true);
  }
  [[= test{}]] void Fatal() {
    trace("fatal");
    assert_equal(1, 2);
    trace("unreachable");
  }
  [[= test{}]] void Throws() {
    trace("throws");
    throw std::runtime_error("unexpected exception");
  }
  [[= test{}]] void Skip() {
    trace("skip");
    skip("missing device");
    trace("unreachable");
  }
  [[= test{}]] void SetupFails() { trace("unreachable"); }
  [[= test{}]] void SetupSkips() { trace("unreachable"); }
  [[= test{}]] void CleanupFails() { trace("cleanup"); }
  [[= test{.disabled = true}]] void OptIn() { trace("opt-in"); }
  [[= test{}]] void Sentinel() {
    trace("sentinel");
    assert_equal(1, state);
  }
};

struct Values {
  [[ = test{}, = parameterize{parameters(-2), parameters(0), parameters(4)} ]] void Sign(int value) {
    trace(std::to_string(value));
    if (value == 0) skip("zero");
    expect_true(value > 0);
    trace("after check");
  }
};
int main(int argc, char** argv) { return run_tests<Flow, Values>(argc, argv); }
