<p align="center">
  <img src="docs/source/_static/AnnoTest.png" width="460" alt="AnnoTest — annotation-based testing for C++26">
</p>

[![Build and Test](https://github.com/EJainDev/AnnoTest/actions/workflows/build_and_test.yml/badge.svg)](https://github.com/EJainDev/AnnoTest/actions/workflows/build_and_test.yml)
[![Documentation](https://readthedocs.org/projects/anno-test/badge/?version=latest)](https://anno-test.readthedocs.io/)
[![License: MIT](https://img.shields.io/badge/license-MIT-lightgray)](LICENSE)

**Unit testing for C++26 without test macros.** Mark a public method with
`[[= test{}]]`. Pick the suite in `main` and the compiler discovers its tests.

[Run your first test](https://anno-test.readthedocs.io/en/latest/usage/getting_started.html) ·
[Benchmarks](#console-runtime-benchmarks) ·
[API reference](https://anno-test.readthedocs.io/en/latest/api/index.html)

```cpp
import annotest;
using namespace annotest;

struct ArithmeticTests {
    [[= test{}]] void addition() {
        assert_equal(4, 2 + 2);
    }
};

int main(int argc, char** argv) {
    return run_tests<ArithmeticTests>(argc, argv);
}
```

```text
Running tests in suite ArithmeticTests
addition: Passed
```

## Console runtime benchmarks

**240 regular tests in 2.003 ms**, including startup and shutdown. Each timing
is the median of 480 launches on Linux x86-64 with GCC 16.1 in
Release mode. The comparison used GoogleTest 1.18.0.

| Workload | AnnoTest | GoogleTest | Time saved vs GoogleTest |
|---|---:|---:|---:|
| Regular | 2.003 ms | 2.417 ms | 17.1% |
| Parameterized | 2.085 ms | 2.500 ms | 16.6% |
| 1 MiB output per case | 11.129 ms | 11.578 ms | 3.9% |

Both frameworks wrote directly to `/dev/null`. The output workload wrote
240 MiB per launch. Terminal rendering, `--capture`, and report generation
can change these timings. See the [benchmark guide](benchmarks/) for build commands and
the [performance documentation](https://anno-test.readthedocs.io/en/latest/performance.html) for the timing method.

## Getting started

[Build the starter project](examples/starter/) or bring over a suite from
[GoogleTest](https://anno-test.readthedocs.io/en/latest/project/migration.html)
or [JUnit Jupiter](https://anno-test.readthedocs.io/en/latest/project/junit.html).
Check [compatibility and known gaps](docs/source/project/compatibility.rst)
before choosing a toolchain.

Choose the [GCC 16.2.0](.devcontainer/gcc/devcontainer.json) or [Bloomberg Clang](.devcontainer/clang/devcontainer.json) dev container. Both provide CMake 4.4.3, Ninja and Python 3.

1. Start Docker with Linux x86-64 container support and install the **Dev Containers** extension in VS Code.
2. Clone this repository and open its root folder in VS Code.
3. Run **Dev Containers: Reopen in Container** from the Command Palette.
4. Once the container opens, start a new VS Code terminal in the repository root.
   Follow [Write and run your first test](https://anno-test.readthedocs.io/en/latest/usage/getting_started.html)
   or [build and run](#build-and-run) the repository tests. The first configuration
   needs network access to fetch dependencies.

### Check both compilers

For AnnoTest 1.0.1, select each container in turn. In its terminal, use a separate build tree for each compiler.

```sh
out="build/check-$CXX"
cmake -S . -B "$out" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=ON -DBUILD_EXAMPLES=ON
cmake --build "$out" -j2
ctest --test-dir "$out" --output-on-failure
```

The pinned Bloomberg image (Clang 21, `f72d85e5`) uses libc++ and `-stdlib=libc++ -freflection-latest`.
Its library lacks C++26 contracts. When `ANNOTEST_HAS_CONTRACTS` is zero,
the contract assertion and expectation helpers, custom handler, contract fixture,
contract example and consumer handler case are unavailable. Native backtraces
replace `std::stacktrace` where necessary. Give annotated factories an explicit
return type such as `std::vector<dynamic_case>`. The pinned Clang fork omits
members with deduced return types from `std::meta::members_of`, so factories
declared with a deduced `auto` return type can silently disappear from discovery.

To use an existing SerialXML 1.0.5 install, add
`-DANNOTEST_USE_INSTALLED_SERIALXML=ON -DCMAKE_PREFIX_PATH=/path/to/prefix`.
Supply that prefix to consumers of the installed AnnoTest package too.
Build SerialXML with the same compiler and standard library as AnnoTest.

## Requirements

AnnoTest implements Linux, macOS, and native Windows backends. The verified Linux x86-64 toolchains are GCC 16.2.0 and Bloomberg clang-p2996
with CMake 4.4.3 and Ninja. Both provide C++26 reflection, annotations and
standard-library modules. Contracts are optional. Release archives target Linux x86-64.
Linux x86-64 is the verified platform. The macOS and Windows backends are
experimental pending native validation. The instructions below cover source builds.

- CMake minimum: 4.3.3. The experimental `import std` setting is version-sensitive.
- C++ standard: 26, with `-freflection` (GCC) or `-freflection-latest` (Clang) propagated by the library target.
- Python 3 is required only when `BUILD_TESTS=ON`.
- CMake fetches [StructuralTuple](https://github.com/EJainDev/StructuralTuple/tree/3c6ff88fdb612c7100d682652114e66526edaff4)
  and [SerialXML 1.0.5](https://github.com/EJainDev/SerialXML/tree/2a1b1b003425a3b7f391c7ea6e818cbfb927c1fb)
  at fixed commits. The first configuration needs Git and network access unless
  you supply [local source trees](docs/source/installation.rst).
- macOS uses Homebrew GCC; Apple Clang does not provide the required reflection support.
- Windows uses MSYS2 UCRT64 GCC and produces native `.exe` files. MSVC is not a
  supported compiler for these C++26 features.
- Stack traces use `std::stacktrace` when available, otherwise native backtraces
  (raw frame addresses on Windows).

## Native platform setup

On macOS, install [Homebrew GCC](https://formulae.brew.sh/formula/gcc):

```sh
brew install gcc cmake ninja python
```

Use `-DCMAKE_CXX_COMPILER=g++-16` in the build command below. On Intel macOS,
Homebrew may build GCC 16 from source when no matching bottle is available; allow
extra time for this installation.

On Windows, install [MSYS2](https://www.msys2.org/) and open its **UCRT64** shell:

```sh
pacman -Syu
# Reopen UCRT64 if the updater asks, then install the native tools:
pacman -S --needed git mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake \
  mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-python
```

Run the build commands from UCRT64. Keep `C:\msys64\ucrt64\bin` on `PATH` when
running executables outside that shell so GCC runtime DLLs can be found. Example
executables have an `.exe` suffix on Windows. Python tests use UTF-8 report output.

## Build and run

From the repository root in either dev container, let CMake use its `CXX`.
Use a fresh build directory when changing compilers.

```sh
cmake -S . -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTS=ON -DBUILD_EXAMPLES=ON
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
```

Outside a container, set `CXX` to the chosen compiler before configuring. Examples are built by
default for a standalone checkout; embedded builds default to the library only.
Self-tests are opt-in. To build only the library, set `BUILD_TESTS=OFF` and
`BUILD_EXAMPLES=OFF`.

```sh
./build/examples/example1_basic
./build/examples/example3_parameterized --list
./build/examples/example3_parameterized --test-name ParameterizedTests.addition.2
./build/examples/example10_reporting --xml-output report.xml
```

A normal run returns `0` when its executed tests pass and `1` on test failures.
Invalid CLI arguments, unknown test names, and report write failures also return `1`.
Self-test fixtures include deliberate failures checked by independent Python tests;
use CTest to run the self-test suite.

## Examples

Follow the [five-lesson tutorial](https://anno-test.readthedocs.io/en/latest/tutorials/index.html)
for a progressive introduction. Its four later checkpoints are in
[`examples/tutorials`](examples/tutorials).

Each example has a runnable `main`. With both build options enabled, CTest runs the fifteen
feature examples and four tutorial checkpoints in addition to the library's self-tests.

| Source | Executable | Demonstrates |
| --- | --- | --- |
| [Basic tests](examples/example01_basic.cpp) | `example1_basic` | Checks, names, exception assertions |
| [Lifecycle](examples/example02_lifecycle.cpp) | `example2_lifecycle` | Fixture reset and cleanup around every instance |
| [Value parameters](examples/example03_parameterized.cpp) | `example3_parameterized` | Argument sets, expected results, value cross products |
| [OS annotations](examples/example04_os_annotations.cpp) | `example4_os_annotations` | Required and disallowed platforms |
| [Death tests](examples/example05_death_tests.cpp) | `example5_death_tests` | Child exit, exceptions, process isolation |
| [Contracts](examples/example06_contracts.cpp) | `example6_contracts` | Pre/post/inline checks under observe semantics |
| [Stack fixture](examples/example07_full_suite.cpp) | `example7_full_suite` | A named suite, hooks, skips and parameterization |
| [Typed tests](examples/example08_typed.cpp) | `example8_typed` | Template argument sets and type cross products |
| [Type and value parameters](examples/example09_dual_parameters.cpp) | `example9_dual_parameters` | Coupled template and function arguments |
| [Reporting and failures](examples/example10_reporting.cpp) | `example10_reporting` | Captured output, XML, fatal/nonfatal behavior |
| [Named and parameterized suites](examples/example11_named_suites.cpp) | `example11_named_suites` | Compile-time names and constructor/type suite parameters |
| [Matchers and threads](examples/example12_matchers_and_threads.cpp) | `example12_matchers_and_threads` | Matchers, grouped checks, helper threads, failure inspection |
| [Suite resources](examples/example13_suite_resources.cpp) | `example13_suite_resources` | Suite hooks, resources, temporary files, nested fixtures |
| [Runtime sources](examples/example14_runtime_sources.cpp) | `example14_runtime_sources` | Providers, CSV/lines, factories, registration, listeners |
| [Execution](examples/example15_execution.cpp) | `example15_execution` | Tags, repetitions, conditions, deadlines, parallel workers |

The reporting example passes normally. To deliberately produce failures:

```sh
ANNOTEST_DEMONSTRATE_FAILURE=1 ./build/examples/example10_reporting --xml-output failures.xml
```

This command returns `1`. The report contains two expectation failures and one assertion
failure in `failure_behavior`. The body continues after the expectations, unwinds at
the assertion, and the runner still executes `later_test`.

## Writing tests

Use `[[= test<"custom name">{}]]` to name a method, or
`[[= test{.disabled = true}]]` to disable it. A suite can likewise use
`struct [[= suite<"custom suite">{}]] MyTests` or `suite{.disabled = true}`.
Test and hook methods must be public. Inaccessible or deleted annotated methods,
hooks with unsupported arguments, tests missing parameterization, empty parameter
sets, duplicate display names, and names with tabs or line breaks are rejected
at compile time. Tests and hooks may receive `test_context&`. Private unannotated
helpers and fixture data are allowed.

Template tests must accept an empty template argument list. Supply default template
arguments, such as `template<typename T = int>`, as needed. Unannotated helpers
without defaults are ignored.

`before_each` and `after_each` run around each executed test, including each
parameterized instance. By default, a fresh fixture is constructed for each test
and parameterized case. `suite{.lifecycle = fixture_lifecycle::shared}` retains
the fixture across cases. Cleanup runs after setup or body exceptions.
Constructors and destructors manage fixture resources. Static `before_all` and
`after_all` hooks manage suite resources while keeping per-test fixtures fresh.
Suite cleanup runs after setup failure and fail-fast; isolated workers run their
own suite hooks.

```cpp
struct FixtureTests {
    int value = 0;
    [[= before_each{}]] void setup() { value = 10; }
    [[= after_each{}]] void cleanup() { value = 0; }
    [[= test{}]] void increment() { assert_equal(11, ++value); }
};
```

A failed `assert_*` records a failure and unwinds the current body. A failed `expect_*`
records a failure and continues at the next statement. Both make the run return `1`;
later tests still execute. Uncaught exceptions and unexpected contract violations
also fail the test. Disabled or OS-filtered tests do not run their hooks.

| Purpose | Assertion | Expectation |
| --- | --- | --- |
| Equality | `assert_equal(expected, actual)` | `expect_equal(expected, actual)` |
| Inequality | `assert_not_equal(expected, actual)` | `expect_not_equal(expected, actual)` |
| Boolean | `assert_true`, `assert_false` | `expect_true`, `expect_false` |
| Numeric tolerance | `assert_near(expected, actual, tolerance)` | `expect_near(expected, actual, tolerance)` |
| Ordering | `assert_less`, `assert_less_equal`, `assert_greater`, `assert_greater_equal` | Corresponding `expect_*` functions |
| Containment | `assert_contains(container, value)` | `expect_contains(container, value)` |
| Null pointer | `assert_null(pointer)` | `expect_null(pointer)` |
| Exception | `assert_throws<E>(callable)`, `assert_throws_exact<E>(callable)` | `expect_throws<E>`, `expect_throws_exact<E>` |
| Contract | `assert_contract_violation`, `assert_no_contract_violation` | Corresponding `expect_*` functions |
| Process death | `assert_death(callable)` | `expect_death(callable)` |

`assert_death` and `expect_death` run a callable in a child process. A thrown exception
in the child counts as death; normal return or exit status zero does not.
Windows relaunches the executable, selects the current test, and replays
its setup and body up to the requested death check. Earlier death callables are
skipped during replay; multiple checks, nested checks, and parameterized cases are
supported. Nested Windows checks replay their enclosing death callables to reach
the selected inner callable.

On Windows, use death checks inside `run_tests` and forward `argc`/`argv` as shown
above. Setup and the body before the death check must be deterministic and safe to
repeat. State from previously executed tests, parent-only resources, and pointers
into another process are not inherited. A child that fails before reaching the
callable reports a failed death check. Output capture is process-wide on all
platforms, so test bodies should finish background writers before returning.

For contract checks, include `<annotest_contract.h>` in exactly one translation unit
per executable and enable `-fcontracts -fcontract-evaluation-semantic=observe` on the
code containing contracts. Observe semantics continue after a violation: the body
must remain safe even with invalid input. See the contract example for safe cases.

## CLI and reports

| Option | Behavior |
| --- | --- |
| `-h`, `--help` | Print usage and exit |
| `-l`, `--list` | List the suite and test names |
| `--list-json` | List versioned discovery metadata as JSON on stdout |
| `-t`, `--test-name NAME...` | Run fully qualified names; repeatable |
| `--filter GLOB`, `--exclude GLOB` | Include or exclude matching names; repeatable |
| `--tag TAG`, `--exclude-tag TAG` | Include or exclude tagged cases; repeatable |
| `--jobs N` | Run up to N subprocesses concurrently |
| `--timeout SECONDS` | Set a hard per-case subprocess deadline |
| `--capture` | Capture stdout and stderr for each in-process test |
| `--no-capture` | Stream in-process output even with reports or listeners |
| `--xml-output FILE` | Write a suite XML report, overwriting the file |
| `--json-output FILE` | Write a JSON report, overwriting the file |

See the [command-line reference](docs/source/api/testing/command_line.rst) for
all options, defaults, limits, and environment variables.

Fully qualified names are `Suite.Test`. Parameterized instances append a one-based
index, such as `ParameterizedTests.addition.2`. Selecting the base method name runs
all its instances. Quote names containing spaces.

Reports include timings, failures, skip totals, and captured stdout/stderr.
When requesting both XML and JSON, choose a different file for each report.
JSON reports use schema version 1 and include tags, formatted parameters, and
structured failure locations. See the command-line reference for downloadable schemas.
XML preserves valid Unicode; forbidden control bytes and malformed UTF-8 appear as
visible `\xNN` escapes. Runtime capture and console diagnostics retain the original bytes.
Ordinary runs stream test output directly. Use `--capture` to suppress it.
Requesting XML or JSON or starting with a registered listener enables capture
unless you pass `--no-capture`. Isolated workers always capture output.
Skipped tests have individual
`<testcase><skipped message="…"/></testcase>` entries in XML. Output capture is
process-wide. Use `--jobs N` for concurrent subprocess execution; concurrent or
recursive in-process runner calls are rejected.

## CMake integration

This consumer project assumes a checkout of this source revision at `../AnnoTest`,
and the first test source above saved as `test.cpp`:

```cmake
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
if(CMAKE_VERSION VERSION_LESS 4.4)
  # Enable reflection when using CMake 4.3.
  if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    string(APPEND CMAKE_CXX_FLAGS " -freflection-latest")
  else()
    string(APPEND CMAKE_CXX_FLAGS " -freflection")
  endif()
endif()

enable_testing()
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory(../AnnoTest annotest-build)

add_executable(my_tests test.cpp)
target_link_libraries(my_tests PRIVATE annotest::annotest)
annotest_discover_tests(my_tests)
```

In either container, use `cmake -S . -B build -G Ninja` with a fresh build
directory. Configure `import std` before `project()`. With CMake 4.3, the shared
standard module needs `-freflection` for GCC or `-freflection-latest` for Bloomberg
Clang in the top-level `CMAKE_CXX_FLAGS` after `project()`. CMake 4.4 propagates
reflection options through the library target. Clang also needs libc++.

For FetchContent, replace `add_subdirectory` with the following, substituting a
published commit containing this API for `<commit>`:

```cmake
include(FetchContent)
FetchContent_Declare(annotest
  GIT_REPOSITORY https://github.com/EJainDev/AnnoTest.git
  GIT_TAG <commit>)
FetchContent_MakeAvailable(annotest)
```

Source builds expose both `annotest` and
`annotest::annotest`; installed packages expose `annotest::annotest`.

To install a standalone library build into a local prefix:

```sh
cmake -S . -B build/install -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTS=OFF -DBUILD_EXAMPLES=OFF
cmake --build build/install --parallel 2
cmake --install build/install --prefix "$PWD/install"
```

By default both dependencies are installed into the same prefix. Keep the three packages
together when relocating the installation.
On builds with contracts, the handler is available as `<annotest_contract.h>`.

In the consumer CMake project above, replace `add_subdirectory` with
`find_package(AnnoTest CONFIG REQUIRED)`. Keep the compiler, standard-module setup,
executable, link target and discovery call. Configure and run with:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH=/absolute/path/to/install
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
```

The installation can be moved to another prefix; point CMake at the new location.
For a custom layout, configure the producer with `CMAKE_INSTALL_INCLUDEDIR` and
`CMAKE_INSTALL_LIBDIR`. If that library directory is outside CMake's default search
layout, pass `-DAnnoTest_DIR=/new/prefix/<libdir>/cmake/AnnoTest` instead of relying
on `CMAKE_PREFIX_PATH`. Bundled dependency packages are resolved beside AnnoTest's
package configuration. Use the same compiler and compatible build settings; CMake
rebuilds module interfaces for the consumer, and the static libraries remain toolchain-specific.

The discovery helper runs the built executable with `--list` and registers each case
in CTest. Discovery failures are build errors: a failed or timed-out `--list`, malformed or
empty output, and duplicate case names cannot produce a successful manifest.
CTest reports missing executables and manifests with a build instruction. Quotes,
semicolons, dollar signs, brackets, and surrounding spaces in names are preserved.
Set `annotest_discover_tests(my_tests DISCOVERY_TIMEOUT 60)` to change the default
30-second listing timeout. Multi-config generators require `ctest -C Debug` or
`-C Release` and keep each configuration's discovery separate.

## API reference

| Topic | Reference |
| --- | --- |
| Test annotations, hooks, names, conditions, and parameters | [Annotations](docs/source/api/testing/annotations.rst) |
| Assertions, messages, failure inspection, and helper threads | [Assertions and expectations](docs/source/api/testing/assertions.rst) |
| Composable value, range, string, exception, and numeric checks | [Matchers](docs/source/api/testing/matchers.rst) |
| Metadata, temporary directories, and shared resources | [Test context](docs/source/api/testing/context.rst) |
| Selection, repetition, isolation, deadlines, and environment defaults | [Command-line reference](docs/source/api/testing/command_line.rst) |
| Nested fixtures, runtime factories, registration, listeners, and reports | [Execution APIs](docs/source/api/testing/execution.rst) |
| Contract checks and violation handling | [Contracts](docs/source/api/testing/contracts.rst) |
| Child-process death, exit status, and stderr checks | [Death tests](docs/source/api/testing/death.rst) |

## Documentation and contributing

See the [documentation](https://anno-test.readthedocs.io/), runnable examples above,
and [self-test guide](tests/README.md). Build the documentation locally with:

```sh
python3 -m venv .venv-docs
.venv-docs/bin/python -m pip install -r docs/requirements.txt
.venv-docs/bin/python -m sphinx -W --keep-going -b html docs/source docs/build/html
```

See [CONTRIBUTING.md](CONTRIBUTING.md) for contribution guidance and [LICENSE](LICENSE)
for the MIT license.
