# Embedded sources

REVISIONS pins the upstream commits. The original MIT notices are in the
respective LICENSE files. Keep those notices and install them with AnnoTest.

- StructuralTuple v1.1 consists of one module, copied unchanged from
  `include/structural_tuple.cxx`. It supplies public parameter types, tuple
  operations and structured bindings. It is built and installed as the canonical
  `structural_tuple::structural_tuple` target, rather than embedded in the
  AnnoTest module file set. If a consuming project already supplies that
  target, both packages reuse it. This keeps the public tuple types and module
  identity shared between AnnoTest and consumers importing StructuralTuple.
- SerialXML is the writer closure from `include/serial_xml` at the pinned
  revision. Each fragment names its original file. The two core fragments
  with validation and annotations are needed by logger. The remaining seven
  fragments are private to the report writer partition. The reader, errors,
  conversion, node parser, pretty-printer and standalone package are omitted.

To refresh the writer, take each listed file after its module declaration,
drop import statements and export specifiers, and rename the namespace
`serial_xml` to `annotest_xml`. Keep global headers in the global module
fragment of deps/serial_xml/writer.cxx. Review upstream import edges and run the XML,
parameterization, failure and relocated installation tests on both compilers.
The optional installed SerialXML mode still uses the upstream package.

With both pinned Git objects available locally, reproduce the byte-for-byte
source and license check without fetching anything:

```sh
python3 tools/verify_vendored.py --serial-xml /path/to/SerialXML \
    --structural-tuple /path/to/StructuralTuple
```
