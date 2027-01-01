#!/usr/bin/env python3
"""Verify the embedded source closure against locally available upstream Git objects."""
import argparse
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
DEPS = ROOT / "deps"
REVISIONS = {
    fields[0]: fields[2]
    for line in (DEPS / "REVISIONS").read_text().splitlines()
    if (fields := line.split())
}


def original(repo, name, path):
    return subprocess.check_output(
        ["git", "-C", str(repo), "show", f"{REVISIONS[name]}:{path}"]
    )


def verify(actual, expected):
    if actual.read_bytes() != expected:
        raise SystemExit(f"Vendored source mismatch: {actual.relative_to(ROOT)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--serial-xml", type=Path, required=True)
    parser.add_argument("--structural-tuple", type=Path, required=True)
    args = parser.parse_args()

    tuple_dir = DEPS / "structural_tuple"
    verify(tuple_dir / "LICENSE", original(args.structural_tuple, "StructuralTuple", "LICENSE"))
    verify(tuple_dir / "structural_tuple.cxx",
           original(args.structural_tuple, "StructuralTuple", "include/structural_tuple.cxx"))

    xml_dir = DEPS / "serial_xml"
    verify(xml_dir / "LICENSE", original(args.serial_xml, "SerialXML", "LICENSE"))
    for fragment in sorted(xml_dir.glob("*.inc")):
        header = fragment.read_text().splitlines()[0]
        upstream_path = header.split("SerialXML ", 1)[1].split(" (", 1)[0]
        lines = original(args.serial_xml, "SerialXML", upstream_path).decode().splitlines()
        declaration = next(i for i, line in enumerate(lines) if line.startswith("export module "))
        content = "\n".join(line for line in lines[declaration + 1:]
                            if not line.startswith(("import ", "export import ")))
        content = content.replace("export ", "").replace("serial_xml", "annotest_xml").strip()
        verify(fragment, (header + "\n" + content + "\n").encode())
    print("All embedded source fragments and licenses match the pinned revisions")


if __name__ == "__main__":
    main()
