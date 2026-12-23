import annotest;

using namespace annotest;

struct Arithmetic {
  [[= test{}]] void addition() { assert_equal(4, 2 + 2); }

  [[= test{}, = parameterize{parameters(3, 9), parameters(-2, 4)}]]
  void square(int input, int expected) {
    assert_equal(expected, input * input);
  }
};

int main(int argc, char** argv) { return run_tests<Arithmetic>(argc, argv); }
