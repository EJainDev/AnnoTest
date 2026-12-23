from support import RunnerTest


class DeathTests(RunnerTest):
    def test_parallel_death_checks_keep_child_status_and_output_separate(self):
        names = ["assert_exit_pass", "expect_return_fail", "assert_signal_pass"]
        _, root = self.report("DeathTests", ["DeathTests." + name for name in names],
                              1, options=["--jobs", "3", "--repeat", "2"])
        cases = root.findall("testcase")
        self.assertCountEqual([case.attrib["name"] for case in cases], names * 2)
        for case in cases:
            failed = case.attrib["name"] == "expect_return_fail"
            self.assertEqual([f.attrib["type"] for f in case.findall("failure")],
                             ["expectation"] if failed else [])
            self.assertEqual("continued" in case.findtext("system-out", ""), failed)

    def test_death_helpers(self):
        expected = {f"{kind}_{behavior}_{result}"
                    for kind in ("assert", "expect")
                    for behavior, result in (("exit", "pass"), ("exception", "pass"), ("signal", "pass"),
                                             ("return", "fail"), ("zero_exit", "fail"))}
        expected.update({"isolation_pass", "multiple_pass", "nested_pass", "nested_return_fail",
                         'quoted "name" café',
                         "parameter_pass.1", "parameter_pass.2"})
        _, names = self.listed_names("DeathTests")
        self.assertEqual(set(names), expected)
        for name in sorted(expected):
            with self.subTest(name=name):
                failed = name.endswith("_fail")
                _, _, case = self.single_case("DeathTests", name, int(failed))
                if failed:
                    kind = "expectation" if name.startswith("expect") else "assertion"
                    failure = self.failure(case, kind)[0]
                    self.assertIn("exited normally with status 0", failure.attrib["message"])
                    if "return" in name and name != "nested_return_fail":
                        self.assertEqual("continued" in case.findtext("system-out", ""), kind == "expectation")
                else:
                    self.assertEqual(case.findall("failure"), [])
                    if name == "nested_pass":
                        output = case.findtext("system-out", "").replace("\r\n", "\n")
                        self.assertIn("nested child\n", output)
                        self.assertIn("second nested child\n", output)
                        self.assertIn("outer survived\n", output)
