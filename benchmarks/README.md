# Benchmarks

Compare AnnoTest and GoogleTest using matching regular, value-parameterized, and
output-heavy tests at 1, 24, 72, and 240 cases. The
[project README](../README.md#console-runtime-benchmarks) summarizes the
[240-case console results](../docs/source/console-times.csv) for AnnoTest and
GoogleTest 1.18.0 on Linux x86-64 with GCC 16.1. The [performance documentation](../docs/source/performance.rst)
describes the balanced timing experiment and how to pin the GoogleTest source
for the standard benchmark matrix.

The command below uses five pairs and builds GoogleTest 1.18.0 from its
pinned commit. Set `FETCHCONTENT_SOURCE_DIR_GOOGLETEST` to use a local checkout.

Run from the repository root in the development container, without concurrent builds:

```sh
cmake -S . -B "build/benchmark-Release" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=OFF -DBUILD_EXAMPLES=OFF \
  -DBUILD_BENCHMARKS=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DCMAKE_CXX_COMPILER_LAUNCHER=
python3 benchmarks/run.py --build-dir "build/benchmark-Release" \
  --sizes 1 24 72 240 --repetitions 5 --runtime-repetitions 5 \
  --output "build/benchmark-Release.json"
python3 benchmarks/check_results.py --release-only build/benchmark-Release.json
```

Warm compilation measures the test source file with dependencies already built,
excluding linking and execution. Samples alternate frameworks and bypass compiler
caches. The checker requires AnnoTest's median to match or beat GoogleTest in
every comparison and verifies source hashes. Reports stay in the build directory.

Add `--cold` to measure clean target builds. Both frameworks build from source. Runtime and
peak memory are also recorded. Both frameworks stream stdout to a discarded
sink.

CMake runs [generate.py](generate.py) during configuration. Inspect the generated
C++ files in `build/benchmark-Release/benchmarks/generated/`. The
[measurement harness](run.py) hashes those files. The [checker](check_results.py)
regenerates the expected inputs in memory using the default three suites.
Keep that default when producing release comparisons.
