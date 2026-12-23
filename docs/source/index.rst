:hide-toc:

AnnoTest
========

.. container:: opening

   .. container:: welcome

      .. raw:: html

         <div class="display-name" aria-hidden="true">Anno<span>Test</span></div>

      .. rubric:: Unit testing for C++26

      Write tests as ordinary methods. Mark them with an annotation and let
      the compiler discover them through reflection.

      .. container:: actions

         :doc:`Get started <usage/getting_started>` :doc:`API reference <api/index>`

   .. container:: editor

      .. container:: filename

         main.cpp

      .. code-block:: cpp

         import annotest;
         using namespace annotest;

         struct Arithmetic {
             [[= test{}]] void addition() {
                 assert_equal(4, 2 + 2);
             }
         };

         int main(int argc, char** argv) {
             return run_tests<Arithmetic>(argc, argv);
         }

      .. container:: sample-run

         .. raw:: html

            <svg viewBox="0 0 20 20" width="18" height="18" aria-hidden="true"><circle cx="10" cy="10" r="8" stroke="currentColor" fill="none"/><path d="m6 10 3 3 5-6" stroke="currentColor" fill="none" stroke-width="1.6"/></svg>

         Arithmetic.addition passed

.. container:: paths

   .. container:: route

      :doc:`Installation <installation>`

      Set up GCC, CMake and Ninja. Link AnnoTest to a new or existing target.

   .. container:: route

      :doc:`Tutorials <tutorials/index>`

      Grow one passing test into a suite with fixtures, parameterized cases and reports.

   .. container:: route

      :doc:`How-to guides <examples/index>`

      Check exceptions, trace a failure or run a test in its own process.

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
      * :doc:`Migrate from GoogleTest <project/migration>`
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
