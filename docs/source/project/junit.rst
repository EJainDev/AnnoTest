Migrating from JUnit Jupiter
============================

Start with one suite. Keep the old executable available while comparing
discovery counts, failure exit status and reports. The starter uses the
installed CMake package. Follow the
`starter build instructions <https://github.com/EJainDev/AnnoTest/tree/main/examples/starter>`_
to build it independently.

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
