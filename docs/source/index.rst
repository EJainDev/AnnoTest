:hide-toc:

AnnoTest
========

.. container:: opening

   .. container:: welcome

      .. raw:: html

         <div class="display-name" aria-hidden="true">Anno<span>Test</span></div>

      .. rubric:: C++26 testing without macros

      Mark a public method with ``[[= test{}]]``. Choose the suite in ``main``
      and the compiler discovers its tests.

      .. container:: actions

         :doc:`Run your first test <usage/getting_started>` :ref:`Benchmarks <runtime-snapshot>`

   .. container:: editor

      .. container:: filename

         main.cpp

      .. code-block:: cpp

         import annotest;
         using namespace annotest;

         struct ArithmeticTests {
             [[= test{}]] void addition() {
                 assert_equal(4, 2 + 2);
             }
         };

         int main(int argc, char** argv) {
             return run_tests<ArithmeticTests>(
                 argc, argv);
         }

      .. container:: sample-run

         .. raw:: html

            <svg viewBox="0 0 20 20" width="18" height="18" aria-hidden="true"><circle cx="10" cy="10" r="8" stroke="currentColor" fill="none"/><path d="m6 10 3 3 5-6" stroke="currentColor" fill="none" stroke-width="1.6"/></svg>

         Running tests in suite ArithmeticTests

         addition: Passed

.. _runtime-snapshot:

.. container:: snapshot

   .. container:: measurement

      .. rubric:: 240 tests in 2.003 ms

      Median time for 480 launches of a regular test suite, including startup
      and shutdown. Linux x86-64, GCC 16.1, Release build,
      console output redirected to ``/dev/null``.

      :doc:`All workloads and methodology <performance>`

   .. raw:: html

      <figure class="timings">
        <figcaption>Console runtime in milliseconds · Lower is faster</figcaption>
        <div><span>AnnoTest</span><i aria-hidden="true" style="--time:2.003"></i><strong>2.003</strong></div>
        <div><span>GoogleTest 1.18.0</span><i aria-hidden="true" style="--time:2.417"></i><strong>2.417</strong></div>
      </figure>

.. container:: paths

   .. container:: route

      :doc:`Installation <installation>`

      Set up GCC or Bloomberg Clang, CMake and Ninja. Link AnnoTest to a new or existing target.

   .. container:: route

      :doc:`Tutorials <tutorials/index>`

      Grow one passing test into a suite with fixtures, parameterized cases and reports.

   .. container:: route

      :doc:`Migrate a suite <project/migration>`

      Port fixtures and assertions from :doc:`GoogleTest <project/migration>`
      or :doc:`JUnit Jupiter <project/junit>`.

.. container:: lookup

   .. container:: topics

      .. rubric:: Write tests

      * :doc:`Annotations <api/testing/annotations>`
      * :doc:`Assertions <api/testing/assertions>`
      * :doc:`Matchers <api/testing/matchers>`
      * :doc:`Parameter sources <api/testing/sources>`

   .. container:: topics

      .. rubric:: Run a suite

      * :doc:`Command-line options <api/testing/command_line>`
      * :doc:`Test execution <api/testing/execution>`
      * :doc:`Results and reports <api/testing/results>`
      * :doc:`Performance <performance>`

   .. container:: topics

      .. rubric:: Explore AnnoTest

      * :doc:`How discovery works <explanation/index>`
      * :doc:`How-to guides <examples/index>`
      * :doc:`Compatibility <project/compatibility>`
      * :ref:`Symbol index <genindex>`

.. toctree::
   :hidden:
   :maxdepth: 2

   tutorials/index
   examples/index
   api/index
   explanation/index
   project/index
