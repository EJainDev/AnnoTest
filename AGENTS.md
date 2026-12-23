# AnnoTest contributor guide

## Choose the smallest extension point

Keep `import annotest;` working for existing consumers. Preserve public names, defaults,
CLI behavior, discovery output, and report schemas when reorganizing internals.

- Start with `include/test.cxx` for the public module, registration overloads, and
  entry points. It assembles the reflection templates in dependency order.
- For new annotations, check `structs.cxx` and the validation and discovery rules in
  `detail/discovery.inc` and `detail/extended_discovery.inc`. Keep the basic discovery
  path in sync when a feature changes which suites qualify for it.
- For fixture lifetime, parameter expansion, and execution plans, follow the corresponding
  files in `include/detail/`. The suite builder connects these pieces.
- Add predicates to the relevant matcher partition. Keep shared matcher composition in
  `matcher_core.cxx` and assertion adapters in `matchers.cxx`. Register new public
  partitions in the CMake modules file set and re-export them from their owning module.
- Put runtime definitions in `include/runtime/`. Registration builds the plan, options
  parses the CLI, and execution manages callbacks, capture, and hooks. Keep run-wide
  orchestration in `runner.cxx`. Scheduling, worker transport, listing, and reporting
  each have a separate file.
- `logger.cxx` assembles result types, listeners, context, failure capture, and XML
  support. Keep platform calls behind `annotest_platform.h`. The library and standalone
  platform tests both compile `platform.cpp`, which selects the backend.

## Keep module boundaries clear

Prefer an implementation unit for independently compiled runtime code. Add it to
the private sources of the annotest target. Use an ordered `.inc` fragment when code
needs the enclosing module's template definitions or local helpers. Check the namespace
at the inclusion site. Preserve dependency order when formatting.

Files under `include/detail/` ship with the module interfaces. Keep build-only helpers
under `include/runtime/`. Never make an installed interface depend on a private file.
When moving branches with coverage exclusions, check `tools/coverage_audit.py`.

## Verify changes

- Use the documented toolchain and presets in README.md. Check `.tools/INDEX.md`
  for local helpers and prerequisites before repeating builds or tests.
- During development, build the affected target and run the relevant CTest subset.
  Pair changes to public behavior with a consumer test. Use the integration tests for
  CLI and report behavior and compile-failure cases for reflection diagnostics.
- At integration, build all test targets and run `ctest --test-dir <build> --output-on-failure`.
  The local Debug audit runs both steps. Report failures and any untested platforms.
- After changing module layout or install rules, install to a private prefix and build
  and test `examples/starter` against it using its README. Keep performance benchmarks
  separate from correctness checks.

For each nontrivial decision, batch related reads and keep one scratch entry:
question → finding → file:line or command → what would invalidate it. Consult that
entry before searching again and carry unresolved entries through compaction.
Reopen only if the file or relevant state changed, a result contradicts the
finding, or a named question is still unanswered. Extract only needed fields
from reports.
