"""Validate real FeatureTests output against both published JSON Schemas."""

import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile

from jsonschema import Draft202012Validator


def validator(name):
    directory = Path(__file__).resolve().parents[1] / 'docs/source/_static'
    schema = json.loads((directory / f'{name}.schema.json').read_text(encoding='utf-8'))
    Draft202012Validator.check_schema(schema)
    return Draft202012Validator(schema)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    binary = parser.parse_args().binary.resolve()
    discovery = validator('discovery')
    report = validator('report')
    for scenario, names, expected in [
        ('', ['FeatureTests.passing', 'FeatureTests.details', 'FeatureTests.skip_case'], 1),
        ('constructors', [], 0),
    ]:
        env = dict(os.environ, ANNOTEST_SCENARIO=scenario)
        with tempfile.TemporaryDirectory() as directory:
            listing = subprocess.check_output([binary, '--list-json'], cwd=directory,
                                              env=env, timeout=20)
            discovery.validate(json.loads(listing))
            path = Path(directory) / 'report.json'
            args = [binary, '--json-output', path]
            if names:
                args.extend(['--test-name', *names])
            result = subprocess.run(args, cwd=directory, env=env, timeout=20, capture_output=True)
            if result.returncode != expected:
                result.check_returncode()
                raise RuntimeError('Expected the intentional failure in FeatureTests.details')
            data = json.loads(path.read_text(encoding='utf-8'))
            report.validate(data)
            if (data['tests'], data['failed'], data['skipped']) != (
                    (3, 1, 1) if names else (6, 0, 0)):
                raise RuntimeError(f'Unexpected report counts for {scenario or names}')


if __name__ == '__main__':
    main()
