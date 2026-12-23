import annotest;
using namespace annotest;

struct [[= suite<"bad\tname">{}]] InvalidSuite {
  [[= test{}]] void body() {}
};

int main(int argc, char** argv) { return run_tests<InvalidSuite>(argc, argv); }
