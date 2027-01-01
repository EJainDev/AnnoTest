#!/usr/bin/env python3
"""Verify relocated solo/mixed installations and a separate FetchContent consumer.

Run after building AnnoTest. Uses only Python's standard library. The producer's
CMake cache controls compiler, configuration and install directory overrides.
"""
import argparse
import json
import os
import shutil
import subprocess
from pathlib import Path


def run(*args):
    print('+', ' '.join(map(str, args)), flush=True)
    subprocess.run(list(map(str, args)), check=True)


def cache_value(cache, key):
    for line in cache.splitlines():
        if line.startswith(key + ':'):
            return line.split('=', 1)[1]
    raise ValueError(f'Missing {key} in producer CMake cache')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', type=Path, required=True)
    parser.add_argument('--cmake', default='cmake')
    parser.add_argument('--work-dir', type=Path,
                        help='Isolated scratch directory (defaults to BUILD_DIR/installation-smoke)')
    parser.add_argument('--config', default='Release')
    parser.add_argument('--parallel', type=int, default=2)
    args = parser.parse_args()
    source = Path(__file__).resolve().parents[1]
    producer = args.build_dir.resolve()
    cache = (producer / 'CMakeCache.txt').read_text()
    compiler = cache_value(cache, 'CMAKE_CXX_COMPILER')
    workspace = args.work_dir.resolve() if args.work_dir else producer / 'installation-smoke'
    if (workspace == producer or workspace in producer.parents
            or workspace == source or workspace in source.parents):
        parser.error('--work-dir must not contain the source or producer build directory')
    if workspace.exists():
        shutil.rmtree(workspace)
    workspace.mkdir()
    # Spaces exercise quoting in both exported targets and test discovery.
    prefix = workspace / 'original prefix'
    relocated = workspace / 'relocated prefix'
    run(args.cmake, '--install', producer, '--config', args.config, '--prefix', prefix)
    prefix.rename(relocated)
    licenses = list(relocated.rglob('licenses/AnnoTest/LICENSE'))
    if len(licenses) != 1 or licenses[0].read_bytes() != (source / 'LICENSE').read_bytes():
        raise RuntimeError('Installed AnnoTest license is missing or differs from the source')
    for dependency in ('structural_tuple', 'serial_xml'):
        notices = list(relocated.rglob(f'licenses/{dependency}/LICENSE'))
        if len(notices) != 1 or notices[0].read_bytes() != (source / 'deps' / dependency / 'LICENSE').read_bytes():
            raise RuntimeError(f'Incorrect installed notice for {dependency}')
    configs = list(relocated.rglob('AnnoTestConfig.cmake'))
    if len(configs) != 1:
        raise RuntimeError(f'Expected one installed AnnoTest config, found {configs}')
    # No exported CMake file may refer to the producer or the original prefix.
    for path in relocated.rglob('*.cmake'):
        contents = path.read_text(encoding="utf-8").replace("\\", "/")
        for forbidden in (str(producer), str(source), str(prefix)):
            if forbidden.replace("\\", "/") in contents:
                raise RuntimeError(f'Non-relocatable path {forbidden} in {path}')

    for mode in ('installed', 'mixed-before', 'mixed-after', 'fetchcontent'):
        build = workspace / mode
        options = [f'-DAnnoTest_DIR={configs[0].parent}'] if mode != 'fetchcontent' else [
            f'-DANNOTEST_SOURCE_DIR={source}']
        if mode.startswith('mixed-'):
            options += [f'-DMIXED_TUPLE_ORDER={mode.removeprefix("mixed-")}',
                        f'-DCMAKE_PREFIX_PATH={relocated}']
            # Locate the package in nonstandard SDK install directories too,
            # just as we locate AnnoTest above. The before-order case has not
            # loaded AnnoTestConfig's sibling-package hint yet.
            tuple_configs = list(relocated.rglob('StructuralTupleConfig.cmake'))
            if len(tuple_configs) > 1:
                raise RuntimeError(f'Expected at most one installed StructuralTuple config, found {tuple_configs}')
            if tuple_configs:
                options.append(f'-DStructuralTuple_DIR={tuple_configs[0].parent}')
        if cache_value(cache, 'ANNOTEST_USE_INSTALLED_SERIALXML') == 'ON':
            options.append(f"-DSerialXML_DIR={cache_value(cache, 'SerialXML_DIR')}")
            if mode == 'fetchcontent':
                options.append('-DANNOTEST_USE_INSTALLED_SERIALXML=ON')
        run(args.cmake, '-S', source / 'tests/consumer', '-B', build, '-G', 'Ninja',
            f'-DCMAKE_CXX_COMPILER={compiler}', f'-DCMAKE_BUILD_TYPE={args.config}', *options)
        run(args.cmake, '--build', build, '--config', args.config, '--parallel', args.parallel)
        ctest = str(Path(args.cmake).with_name('ctest')) if '/' in args.cmake else 'ctest'
        listing = subprocess.run([ctest, '--test-dir', str(build), '-C', args.config,
                                  '--show-only=json-v1'], check=True, capture_output=True, text=True)
        names = {test['name'] for test in json.loads(listing.stdout)['tests']}
        expected = {'ConsumerTests.arithmetic',
                    'ConsumerTests.death check with spaces',
                    'ConsumerTests.public_matchers_and_failure_capture',
                    'ConsumerTests.parameters_work.1', 'ConsumerTests.parameters_work.2'}
        if cache_value(cache, 'ANNOTEST_HAS_CONTRACTS') == '1':
            expected.add('ConsumerTests.contract handler')
        if names != expected:
            raise RuntimeError(f'{mode} discovery mismatch: {names}')
        binary = build / ('consumer.exe' if os.name == 'nt' else 'consumer')
        discovery = subprocess.run([str(binary), '--list-json'], check=True,
                                   capture_output=True, text=True)
        data = json.loads(discovery.stdout)
        actual = {case['full_name'] for suite in data['suites'] for case in suite['tests']}
        if data['schema_version'] != 1 or actual != expected:
            raise RuntimeError(f'{mode} JSON discovery mismatch: {data}')
        run(ctest, '--test-dir', build, '-C', args.config, '--output-on-failure')
    print('Relocated solo and mixed-module installations and FetchContent consumers passed', flush=True)


if __name__ == '__main__':
    main()
