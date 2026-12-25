"""Verify execution independently of the runner's own pass/fail totals."""
from itertools import combinations
from pathlib import Path
import tempfile
import xml.etree.ElementTree as ET

from support import RunnerTest


class FlowTests(RunnerTest):
    # Failure count, skipped flag and events between setup and teardown.
    cases = {
        'Pass': (0, False, ['pass']),
        'Nonfatal': (2, False, ['nonfatal', 'continued']),
        'Fatal': (1, False, ['fatal']),
        'Throws': (1, False, ['throws']),
        'Skip': (0, True, ['skip']),
        'SetupFails': (1, False, []),
        'SetupSkips': (0, True, []),
        'CleanupFails': (1, False, ['cleanup']),
        'OptIn': (0, False, ['opt-in']),
        'Sentinel': (0, False, ['sentinel']),
    }

    def check_run(self, options, expected, events):
        with tempfile.TemporaryDirectory() as directory:
            report = Path(directory) / 'flow.xml'
            result = self.run_binary('FlowTests', ['--no-capture', '--xml-output', str(report), *options])
            status = int(any(count for _, count, _ in expected))
            self.assertEqual(result.returncode, status, result.stdout + result.stderr)
            actual = [(case.attrib['name'], len(case.findall('failure')), case.find('skipped') is not None)
                      for case in ET.parse(report).iter('testcase')]
            self.assertEqual(actual, expected)
            self.assertEqual([line[6:] for line in result.stdout.splitlines() if line.startswith('event ')],
                             events)

    def check_flow(self, selected, filters, exclude=(), run_disabled=False):
        options = ['--run-disabled'] if run_disabled else []
        for pattern in filters:
            options.extend(['--filter', 'Flow.' + pattern])
        for pattern in exclude:
            options.extend(['--exclude', 'Flow.' + pattern])
        expected, events = [], []
        for name in selected:
            if name == 'OptIn' and not run_disabled:
                expected.append((name, 0, True))
                continue
            failures, skipped, body = self.cases[name]
            expected.append((name, failures, skipped))
            events.extend(['setup', *body, 'teardown'])
        self.check_run(options, expected, events)

    def test_continuation_after_exceptions_failures_and_skips(self):
        self.check_flow(self.cases, ['*'])

    def test_fatal_and_nonfatal_control_flow(self):
        self.check_flow(['Nonfatal', 'Fatal', 'Sentinel'], ['*atal', 'Sentinel'])

    def test_teardown_after_setup_aborts(self):
        self.check_flow(['SetupFails', 'SetupSkips', 'CleanupFails'], ['Setup*', 'Cleanup*'])

    def test_skips_alone_exit_successfully(self):
        self.check_flow(['Skip', 'SetupSkips'], ['Skip', 'SetupSkips'])

    def test_exclusions_prevent_fixture_creation(self):
        self.check_flow(['Skip', 'Sentinel'], ['S*'], ['Setup*'])

    def test_fresh_fixture_for_successive_passes(self):
        self.check_flow(['Pass', 'Sentinel'], ['P?ss', 'Sent*'])

    def test_enabled_by_request(self):
        self.check_flow(['OptIn'], ['OptIn'], run_disabled=True)

    def test_reversed_duplicate_filters_preserve_declaration_order(self):
        active = [name for name in self.cases if name != 'OptIn']
        for first, second in combinations(active, 2):
            with self.subTest(first=first, second=second):
                self.check_flow([first, second], [second, first, second])

    def test_parameter_failure_skip_and_continuation(self):
        self.check_run(['--filter', 'Values.Sign*'],
                       [('Sign.1', 1, False), ('Sign.2', 0, True), ('Sign.3', 0, False)],
                       ['-2', 'after check', '0', '4', 'after check'])
