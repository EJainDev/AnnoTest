Compatibility and API stability
===============================

AnnoTest uses C++26 annotations and explicit suite selection. The table maps
common testing tasks to the closest supported API. A project that relies on
GoogleTest macros, flags or report consumers needs a migration check.

.. list-table::
   :header-rows: 1
   :widths: 23 23 24 30

   * - Task
     - JUnit Jupiter
     - GoogleTest
     - AnnoTest
   * - Define a case
     - ``@Test``
     - ``TEST``, ``TEST_F``
     - Public ``[[= test{}]]`` method
   * - Set up and clean up each case
     - ``@BeforeEach``, ``@AfterEach``
     - ``SetUp``, ``TearDown``
     - ``before_each``, ``after_each``
   * - Suite hooks
     - ``@BeforeAll``, ``@AfterAll``
     - ``SetUpTestSuite``, ``TearDownTestSuite``
     - Static ``before_all``, ``after_all``
   * - Supply values
     - ``@ParameterizedTest``
     - ``TEST_P`` and instantiation
     - ``parameterize`` with ``parameters`` rows
   * - Repeat a test
     - ``@RepeatedTest``
     - Runner repeat flag
     - ``test{.repetitions = 3}`` or ``--repeat``
   * - Disable a case
     - ``@Disabled``
     - ``DISABLED_`` prefix
     - ``test{.disabled = true}``
   * - Require equality
     - ``assertEquals``
     - ``ASSERT_EQ``
     - ``assert_equal(expected, actual)``
   * - Require an exception
     - ``assertThrows``
     - ``ASSERT_THROW``
     - ``assert_throws<E>(callable)``
   * - Match a value
     - External matcher library
     - ``EXPECT_THAT`` with GoogleMock matchers
     - ``expect_that(value, matcher)``
   * - Select cases
     - Tags and selectors
     - ``--gtest_filter``
     - ``--tag``, ``--filter``, ``--exclude``
   * - Isolate a terminating call
     - Custom child process
     - Death tests
     - :doc:`Death and exit checks </api/testing/death>`

Known gaps
----------

* There is no process-wide GoogleTest environment registry. Suite hooks run
  at suite scope and may run in separate worker processes.
* The runner has no GoogleTest throw-on-failure mode. Choose a fatal assertion
  or a nonfatal expectation at the call site.
* GoogleTest CLI flags are unsupported. Update launch scripts and verify XML
  consumers against a real report before switching CI.
* There is no built-in mock framework. Keep tests that depend on GoogleMock
  in their existing executable until their doubles have been ported.

For the source frameworks see the
`JUnit annotations <https://docs.junit.org/current/writing-tests/annotations.html>`_,
`GoogleTest advanced guide <https://google.github.io/googletest/advanced.html>`_
and `GoogleMock guide <https://google.github.io/googletest/gmock_for_dummies.html>`_.

Version 1 compatibility
-----------------------

The planned 1.0 compatibility commitment covers documented public declarations exported
by ``annotest``, the CMake target and discovery helper, documented CLI options
and exit codes, and required fields in versioned reports. Within 1.x, new
options and optional fields may be added. Consumers should tolerate unknown
fields. Deprecations should include a migration path before removal in a
major release.

Internal modules, diagnostic wording, console formatting, binary layouts and
compiler module files are outside that commitment. Rebuild the library and
its consumers with compatible compiler and standard library versions.
