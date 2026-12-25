Migrating from GoogleTest
=========================

Start with one suite and keep both executables available while you port it.
Compare the discovered names, then run a passing case, a deliberately failing
case and a skipped case. Check the process status and the report your CI reads.
This catches missing registrations and filters that accidentally select nothing.

Port a fixture
--------------

Consider a GoogleTest fixture with a setup method and two checks.

.. code-block:: cpp

   class Counter : public testing::Test {
   protected:
     int value = 0;
     void SetUp() override { value = 3; }
   };

   TEST_F(Counter, Increment) {
     ASSERT_EQ(3, value);
     EXPECT_EQ(4, ++value);
   }

Use a public method for each test. Remove the base class and annotate the
setup method. List the suite in the executable's entry point.

.. code-block:: cpp

   import annotest;
   using namespace annotest;

   struct Counter {
     int value = 0;

     [[= before_each{}]] void setup() { value = 3; }

     [[= test{}]] void Increment() {
       assert_equal(3, value);
       expect_equal(4, ++value);
     }
   };

   int main(int argc, char** argv) {
     return run_tests<Counter>(argc, argv);
   }

The case still has the name ``Counter.Increment``. For a plain ``TEST``, omit
the fixture fields and hooks. Add further suites to the template argument
list, for example ``run_tests<Counter, Arithmetic>(argc, argv)``. Forward the
original arguments so workers can select and run the right case.

Intentional differences
-----------------------

**Discovery.** Linking an object file containing an annotated struct does
not select its suite. The runner discovers methods on the types you pass to
``run_tests``. Check ``--list-json`` after moving cases between translation units.

**Control flow.** A GoogleTest fatal assertion returns from the function
containing it. An AnnoTest fatal assertion can unwind through the calling
test as well. If a helper must record a failure and let its caller keep
working, use an expectation and return an explicit result. Keep resource
cleanup in destructors or ``after_each`` hooks. Avoid a catch-all around
assertions or skips that would swallow the runner's control flow.

**Disabling and skipping.** Mark a disabled case with
``[[= test{.disabled = true}]]``. A ``DISABLED_`` prefix is just part of its
name. Use ``skip("missing device")`` when a prerequisite is unavailable at
runtime. A disabled case appears as skipped in the XML report by default.
``--run-disabled`` enables it while preserving operating system restrictions.

**Fixture lifetime.** Each case gets a fresh fixture by default. Move
``TearDown`` to an ``after_each`` method. For ``SetUpTestSuite`` and
``TearDownTestSuite``, use public static methods annotated with
``before_all`` and ``after_all``. Workers reconstruct fixtures in separate
processes. Avoid relying on shared mutable state across ``--jobs`` or
``--isolate`` invocations.

Translate assertions
--------------------

.. list-table::
   :header-rows: 1

   * - GoogleTest
     - AnnoTest
   * - ``ASSERT_EQ(expected, actual)``
     - ``assert_equal(expected, actual)``
   * - ``EXPECT_TRUE(ready)``
     - ``expect_true(ready)``
   * - ``EXPECT_NEAR(x, y, delta)``
     - ``expect_near(x, y, delta)``
   * - ``ASSERT_THROW(read(), Error)``
     - ``assert_throws<Error>([&] { read(); })``
   * - ``EXPECT_THAT(value, Eq(4))``
     - ``expect_that(value, eq(4))``
   * - ``GTEST_SKIP() << "offline"``
     - ``skip("offline")``

Use :doc:`/api/testing/assertions` and :doc:`/api/testing/matchers` to
choose the appropriate comparison. Review death tests separately. A plain
``assert_death`` checks termination and does not by itself verify an expected
diagnostic. See :doc:`/api/testing/death`.

Port parameterized cases
------------------------

Replace ``TEST_P`` and ``GetParam()`` with method arguments. The starter
shows two rows on the same method and a separate ordinary case.

.. literalinclude:: ../../../examples/starter/main.cpp
   :language: cpp

For these rows, the discovered names are ``Arithmetic.square.1`` and
``Arithmetic.square.2``. Update selectors that previously referred to
GoogleTest's zero-based ``/0`` and ``/1`` suffixes. Use
:doc:`/api/testing/sources` for data supplied at runtime.

Move the build and CI
---------------------

Check the :doc:`/installation` toolchain requirements first. Replace
``GTest::gtest_main`` with ``annotest::annotest``, supply your own main and
replace ``gtest_discover_tests`` with ``annotest_discover_tests``. The installed
package starter uses the following CMake configuration.

.. literalinclude:: ../../../examples/starter/CMakeLists.txt
   :language: cmake

Run these checks from the starter build directory.

.. code-block:: sh

   ./arithmetic_tests --list-json
   ./arithmetic_tests --filter 'Arithmetic.square*' --xml-output squares.xml
   ctest --output-on-failure

Expect three discovered cases and two cases in the filtered report.
Translate runner flags in scripts and IDE configurations as well.

.. list-table::
   :header-rows: 1

   * - GoogleTest
     - AnnoTest
   * - ``--gtest_filter=A.*:B.*-*.slow``
     - ``--filter 'A.*' --filter 'B.*' --exclude '*.slow'``
   * - ``--gtest_also_run_disabled_tests``
     - ``--run-disabled``
   * - ``--gtest_repeat=5``
     - ``--repeat 5``
   * - ``--gtest_shuffle --gtest_random_seed=42``
     - ``--seed 42``
   * - ``--gtest_output=xml:results.xml``
     - ``--xml-output results.xml``

A seed reproduces ordering within AnnoTest. Do not assume the two runners
produce identical orders or shard assignments. AnnoTest repeats individual
cases and reports each invocation separately. Inspect :doc:`/api/testing/results`
before switching dashboards or failure parsers.

What needs a separate plan
--------------------------

AnnoTest has no built-in GoogleMock replacement, process-wide GoogleTest
environment registry or throw-on-failure flag. Keep mock-dependent suites
in a separate executable while you port their doubles. For global resources,
choose a lifecycle that also works when workers launch independently.
See :doc:`compatibility` and :doc:`/api/testing/command_line` for details.
