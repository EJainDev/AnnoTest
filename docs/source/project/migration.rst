Moving from JUnit or GoogleTest
===============================

Start with one suite. Keep the old executable available while comparing
discovery counts, failure exit status and reports. The starter uses the
installed CMake package. Follow the
`starter build instructions <https://github.com/EJainDev/AnnoTest/tree/main/examples/starter>`_
to build it independently.

From JUnit Jupiter
------------------

Replace ``@Test`` with ``[[= test{}]]`` on a public method. Put each
argument row directly in the annotation and receive the values as ordinary
method parameters. This example has three cases, including two squares.

.. literalinclude:: ../../../examples/starter/main.cpp
   :language: cpp

By default each row gets its own fixture. Move ``@BeforeEach`` and
``@AfterEach`` logic into public methods annotated with ``[[= before_each{}]]``
and ``[[= after_each{}]]``. Use public static methods for suite hooks.
Keep the expected value first when translating ``assertEquals``. When
translating ``assertThrows``, pass a lambda that performs the operation.

From GoogleTest
---------------

Turn the fixture into an ordinary struct. Replace ``TEST_F`` bodies with
public methods and list the struct in ``run_tests``. Forward the original
arguments so subprocesses can repeat the selection. For example, this check
records a failure and continues to the next statement.

.. code-block:: cpp

   // EXPECT_EQ(4, value);
   expect_equal(4, value);

Use ``assert_equal`` when later statements depend on the comparison.
Fatal assertions can unwind out of a helper. Keep cleanup in destructors or
teardown hooks. Replace ``EXPECT_THAT(value, Eq(4))`` with
``expect_that(value, eq(4))``. Review :doc:`/api/testing/matchers` for
the available predicates.

Replace ``gtest_discover_tests`` with ``annotest_discover_tests`` after
linking the installed target. The starter's entire build definition is below.

.. literalinclude:: ../../../examples/starter/CMakeLists.txt
   :language: cmake

Check selection and reporting from the starter build directory.

.. code-block:: sh

   ./arithmetic_tests --list
   ./arithmetic_tests --filter 'Arithmetic.square*' --xml-output squares.xml
   ctest --output-on-failure

The filtered report should contain two cases. Migrate CI filters separately
from test bodies and review :doc:`compatibility` before retiring the old runner.
