# Testing AnnoTest

Run from the checkout root in the GCC 16.2.0 or Bloomberg clang-p2996
dev container. Both use Ninja and CMake 4.4.3. The GCC preset's historical
`16-1` suffix selects `g++` from PATH.

```sh
# GCC
cmake --preset test-release-gcc-16-1 -DBUILD_EXAMPLES=ON
cmake --build --preset build-test-release --parallel 2
ctest --preset test-release
python3 tools/check_installation.py --build-dir build/test-release

# Bloomberg Clang
cmake --preset test-release-clang
cmake --build --preset build-test-release-clang --parallel 2
ctest --preset test-release-clang
python3 tools/check_installation.py --build-dir build/test-clang
```

The Clang image lacks contracts, so it omits the contract example,
integration fixture and consumer handler case. All other tests run on both.

Tests require the library's C++26 reflection compiler and Python 3. Python uses
only its standard library. `BUILD_TESTS=OFF` does not require Python.

With GCC 16 available as `g++`, use the dedicated Debug test preset:

```sh
cmake --preset test-debug-gcc-16-1
cmake --build --preset build-test-debug --parallel 2
ctest --preset test-debug
```

The `test-release` test preset selects the corresponding Release build.

The C++ executables are fixtures, including deliberate failing tests. The Python
integration tests invoke individual cases with a timeout, check exit status and
continuation, and independently parse reports with `xml.etree.ElementTree`.
Running a fixture without filters may therefore return 1; run CTest to verify
that both success and failure behavior match expectations.

The CLI checks include integer limits, overflow, whitespace, malformed numeric
values, nonfinite deadlines, strict Boolean values, and preservation of existing
reports when argument validation fails. Selection checks cover intersecting
filters and tags, exclusion precedence, and disjoint, complete shard partitions
across repeated, shuffled, nested, dynamic, disabled, and worker-executed cases.
Execution checks compare XML and JSON for mixed passing, failing, error, and
skipped results, verify condition context across repetitions and workers, and
check continuation after worker crashes and timeouts.

For a focused regression run after building, use
`ctest --test-dir build -R 'test_parity|capture.faults' --output-on-failure`.
The parity tests compare wildcard selection with Python's matching rules for
the shared pattern syntax, and unordered matching with an exhaustive search
over all three-by-three compatibility matrices. Numeric checks exercise signed
extremes, mixed signs, adjacent floats and relative tolerances. Console tests
run without listeners or report files so the compact execution path is tested
independently of XML and JSON reporting.

On Linux, `capture.faults` injects interrupted and short reads, size changes
and stream creation failures. It checks binary output, file offsets and open
descriptor counts using `/proc/self/fd`. The manual Native portability tests
workflow runs the suite on macOS and Windows and saves CTest results as JUnit.

Run `ctest --test-dir build -L flow --output-on-failure` for the execution
order checks. They compare an independent trace of setup, body and cleanup
with the XML outcomes and process status. They exercise all 36 pairs of
enabled fixture tests with reversed, duplicated selectors.

## Coverage and packaging

The coverage audit is `tools/coverage_audit.py`. Linux CI enforces `--minimum-percent 95`
and uploads its JSON report. The default threshold is 100%; `--report-only` disables
the threshold for local inspection. It measures reachable runtime
source-associated branches, excluding documented compiler and
unreachable cleanup outcomes. Constant evaluation and compile-failure tests are
separate checks. Coverage of one platform or template specialization does not
establish coverage of every supported platform or C++ type.

Package integration is checked separately after the producer build:

```sh
python3 tools/check_installation.py --build-dir build
```

The installed and FetchContent consumers in `tests/consumer` exercise the public
link target, contract-handler header, assertions, parameters, death checks, and CTest discovery.
The check verifies relocated installation paths and exported CMake configuration.
Use `--cmake /path/to/cmake` to select a CMake version for the consumer checks.

The V1 integration category covers static suite hooks with fresh/shared/nested
fixtures, repetitions, factory discovery, registered fixtures, helper-thread
listeners, and subprocess cleanup failures. Eight compile-failure fixtures check
invalid suite-hook declarations. The example gallery also runs through CTest,
including a separate parallel-worker invocation.

JSON discovery (`--list-json`) and execution reports carry schema version 1.
The downloadable schemas live in `docs/source/_static/`; schema validation is an
additional check and does not add dependencies to the standard-library-only
Python integration tests.

The benchmark gate has independent Python tests for complete and incomplete
matrices, equality, stale library, workload, and tool hashes, malformed samples, and
ratios calculated from raw data. Run them directly with
`python3 tests/test_benchmark_gate.py`, or through CTest. Compilation performance
is measured separately from the functional suite; see
[the benchmark guide](../benchmarks/README.md) for reproduction commands.
