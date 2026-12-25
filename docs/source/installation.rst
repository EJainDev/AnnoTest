.. _installation:

Installing
==========

.. index::
   single: requirements
   single: GCC
   single: CMake
   single: Ninja

Requirements
------------

Linux x86-64 is the verified platform. The macOS and native Windows backends
are experimental pending native validation. Build with GCC 16
or newer, CMake 4.3.3 or newer, and Ninja. The compiler must provide C++26
reflection, annotations, standard-library modules, and contracts. Apple Clang
and MSVC are not supported toolchains for these features.

Python 3 is needed for the self-tests and installation checks. The first
configuration uses Git to fetch two dependencies at fixed commits. Installed
copies on the build machine do not determine which sources AnnoTest uses.

* `StructuralTuple <https://github.com/EJainDev/StructuralTuple/tree/7ad88be28ceece1d6d41da72754c6cf2c969fd6d>`_
  supplies compile-time parameter sets.
* `SerialXML v1.0.4.1 <https://github.com/EJainDev/SerialXML/releases/tag/v1.0.4.1>`_
  writes XML reports. This packaging correction provides CMake version 1.0.4.
  The source revision is ``3af6d47b328e2ff451244852b191a56762109a18``.

For an offline build, check out the same revisions ahead of time and pass
their absolute source paths as ``-DFETCHCONTENT_SOURCE_DIR_STRUCTURAL_TUPLE=...``
and ``-DFETCHCONTENT_SOURCE_DIR_SERIAL_XML=...``. CMake trusts these overrides.
Both dependencies install alongside AnnoTest. Move the entire prefix together.

.. index::
   single: Linux
   single: macOS
   single: Windows

Platform setup
--------------

On Linux, use GCC 16 and the repository's development container, or an equivalent
native installation of the compiler, CMake, and Ninja.

On macOS, install the Homebrew tools:

.. code-block:: sh

    brew install gcc cmake ninja python

Select ``g++-16`` explicitly; macOS's default C++ compiler is Apple Clang.

On Windows, install `MSYS2 <https://www.msys2.org/>`_ and open **UCRT64**:

.. code-block:: sh

    pacman -Syu
    # Reopen UCRT64 if requested by the updater.
    pacman -S --needed git mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake \
      mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-python

Build and run from UCRT64. The binaries are native Windows ``.exe`` files.
Keep the UCRT64 ``bin`` directory on ``PATH`` when running outside this shell
so that GCC runtime DLLs can be found.

.. index::
   single: installation

Build and install
-----------------

.. code-block:: sh

    git clone https://github.com/EJainDev/AnnoTest.git
    cd AnnoTest
    cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=g++ \
      -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=ON -DBUILD_EXAMPLES=ON
    cmake --build build --parallel 2
    ctest --test-dir build --output-on-failure
    cmake --install build --prefix /path/to/annotest

Use ``g++-16`` on macOS. Standalone builds enable examples by default; embedded
builds default to the library only. Self-tests are opt-in. Set
``BUILD_TESTS=OFF`` and ``BUILD_EXAMPLES=OFF`` for a library-only build.
``CMAKE_INSTALL_INCLUDEDIR`` and ``CMAKE_INSTALL_LIBDIR`` support custom layouts.

.. index::
   single: CMake integration
   single: annotest_discover_tests
   single: FetchContent

Installed consumer
------------------

The consumer must configure C++26 standard-library modules before ``project()``.
CMake's experimental import-std UUID depends on the CMake version:

.. code-block:: cmake

    cmake_minimum_required(VERSION 4.3.3)
    set(CMAKE_CXX_STANDARD 26)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    if(CMAKE_VERSION VERSION_LESS 4.4)
      set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
    else()
      set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "f35a9ac6-8463-4d38-8eec-5d6008153e7d")
    endif()
    set(CMAKE_CXX_MODULE_STD ON)
    project(MyTests LANGUAGES CXX)
    # Enable reflection when using CMake 4.3.
    if(CMAKE_VERSION VERSION_LESS 4.4)
      string(APPEND CMAKE_CXX_FLAGS " -freflection")
    endif()
    find_package(AnnoTest CONFIG REQUIRED)
    enable_testing()
    add_executable(my_tests main.cpp)
    target_link_libraries(my_tests PRIVATE annotest::annotest)
    annotest_discover_tests(my_tests)

Pass ``-DCMAKE_PREFIX_PATH=/path/to/annotest`` when configuring the consumer.
The package installs its module sources and contract-handler header, and exports
the reflection flags and required link libraries. Prefixes can be relocated.
The same target and discovery helper are available with ``FetchContent``.

.. index::
   single: release packages

Release packages
----------------

The Linux x86-64 archive contains compiled libraries, module sources, and
CMake package files. Use a compiler and runtime compatible with the release
build. For macOS and Windows, build from source.

Download the archive and ``SHA256SUMS`` from the same release into an empty
directory. Run these commands there, replacing the project path with
your own. The archive uses a custom library directory.

.. code-block:: sh

   sha256sum --check SHA256SUMS
   tar -xzf annotest-*-linux-x86_64.tar.gz
   cmake -S /path/to/project -B build -G Ninja \
     -DCMAKE_CXX_COMPILER=g++ \
     -DAnnoTest_DIR="$PWD/package/lib/annotest-sdk/cmake/AnnoTest"
   cmake --build build
   ctest --test-dir build --output-on-failure

Continue with :ref:`getting_started` for a guided first test, or use
:doc:`/api/index` to look up the public API.
