Performance
===========

.. index::
   single: compilation benchmarks
   single: GoogleTest comparison

Test-file compilation
---------------------

The compilation benchmark compares matching AnnoTest and GoogleTest test
translation units in the Release configuration. The matrix contains
1, 24, 72, and 240 cases for each of three workloads:

* Regular tests with fixture setup, cleanup, and an integer equality assertion.
* Value-parameterized tests with the same number of concrete invocations.
* Regular tests that also write 1 MiB of output per invocation.

Each executable verifies that every expected test body executed. Both frameworks
use fresh fixtures and matching checks. Workloads use three fixture classes,
except that the one-case workload uses one.

Warm compilation measures direct compiler invocations for the test source file,
with framework libraries and module interfaces already built. It excludes
linking, dependency scanning, configuration, downloads, and test execution.
Compiler caches are bypassed. Both frameworks use the same compiler, C++26
language mode, and build-type flags; AnnoTest also uses its required reflection
and module options. Neither target uses unity builds or a precompiled header.
Both executables are built and validated before measurement. Compiler samples
are paired, with the first framework alternating between pairs and workloads;
reports record the sample order.

Run the benchmark checker separately from CI. Use ``--release-only`` to check
the 12 Release comparisons. By default, the checker also tests the development
configuration.
It recomputes medians from at least three positive, finite raw samples, verifies
the library, workload, harness, and generator source hashes, and requires an AnnoTest / GoogleTest
ratio no greater than 1.0 for every comparison. Performance depends on the
compiler, hardware, build settings, and test contents; these workloads do not
establish compilation times for every application.

Console runtime with 240 cases
------------------------------

On 2026-12-23, AnnoTest finished sooner than GoogleTest 1.18.0 in 1,386 of
1,440 paired launches. The table gives median wall times for each executable,
including startup and shutdown. Percentages use unrounded medians.

.. csv-table::
   :file: console-times.csv
   :header-rows: 1

Both frameworks ran with stdout redirected to ``/dev/null``. The output workload wrote 240 MiB per launch. These results
exclude terminal rendering, output capture and report generation.

The comparison used Linux x86-64 Release builds with GCC 17 experimental
and ``-O3 -DNDEBUG``. Each workload ran on logical CPU 3 and then CPU 8,
on separate physical cores. On each CPU, one warmup block preceded 40
measured blocks. Each block ran all six orderings of AnnoTest, GoogleTest and a third control executable
once, shuffling the order of those six triplets. This gave 480 timed
launches per executable per workload.

To check timing variation, we subtracted AnnoTest time from GoogleTest time
within each triplet and took the median difference per block. For each CPU
and workload, the 10th and 31st smallest of 40 block medians give a
nonparametric 99.9% confidence interval for the median saving, assuming
independent blocks. All six intervals were above zero. Shared machine load
can correlate blocks, and individual runs can still favor GoogleTest.

Run the benchmark matrix
------------------------

The standard matrix measures both frameworks across all four case counts.
It uses fewer runtime samples than the 240-case experiment above. Run these
commands from the repository root on an idle machine.

.. code-block:: sh

   cmake -S . -B "build/benchmark-Release" -G Ninja \
     -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-16 \
     -DBUILD_TESTS=OFF -DBUILD_EXAMPLES=OFF \
     -DBUILD_BENCHMARKS=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
     -DCMAKE_CXX_COMPILER_LAUNCHER=
   python3 benchmarks/run.py --build-dir "build/benchmark-Release" \
     --sizes 1 24 72 240 --repetitions 3 --runtime-repetitions 5 \
     --output "build/benchmark-Release.json"
   python3 benchmarks/check_results.py --release-only build/benchmark-Release.json

.. index::
   single: clean builds
   single: runtime measurements

Clean builds
------------

Use the Release directory configured above. The benchmark build fetches the
pinned GoogleTest 1.18.0 sources.

.. code-block:: sh

   python3 benchmarks/run.py --build-dir "build/benchmark-Release" \
     --sizes 1 --workloads regular --repetitions 3 --runtime-repetitions 5 \
     --cold --output "build/benchmark-Release-clean.json"

The harness also records whole-executable runtime, including startup, discovery,
fixtures, assertions, output handling, and shutdown. AnnoTest invokes a runner
per fixture class. GoogleTest uses one global runner. The harness discards
stdout for both frameworks. Runtime samples measure the default serial
execution path. Process peak RSS includes launch overhead.

The `benchmark generator, measurement harness, and checker
<https://github.com/EJainDev/AnnoTest/tree/main/benchmarks>`_ are
available in the repository. JSON reports include all wall-time and RSS samples,
object sizes, exact commands, toolchain metadata, and source hashes.
