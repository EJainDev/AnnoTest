module;
#ifdef __clang__
#include <meta>
#endif
module annotest;

import std;
#ifdef ANNOTEST_USE_INSTALLED_SERIALXML
import serial_xml;
#else
import :xml_writer;
#endif

namespace annotest {
namespace {
// Keep value-bearing annotations and their reflection in the same implementation
// unit. Bloomberg Clang loses annotation values when reading a module interface.
// The views borrow the report strings and child entries until to_xml returns.
struct test_view {
  [[ = xml::attribute, = xml::name{"classname"} ]] std::string_view test_class;
  [[= xml::attribute]] std::string_view name;
  [[= xml::attribute]] double time;
  [[= xml::attribute]] std::string_view file;
  [[= xml::attribute]] std::size_t line = 0;
  [[= xml::attribute]] unsigned int errors;

  [[= xml::name{"system-out"}]] std::string_view sysout;
  [[= xml::name{"system-err"}]] std::string_view syserr;

  [[ = xml::raw, = xml::iter{"failure", "failures"},
     = xml::exclude_on_empty ]] std::span<const failure_xml_log>
      failures;
  [[ = xml::raw, = xml::iter{"skipped", "skipped"},
     = xml::exclude_on_empty ]] std::span<const skipped_xml_log>
      skip_entries;
  [[ = xml::iter{"property", "properties"}, = xml::exclude_on_empty ]] std::span<const property_xml_log>
      properties;
};

struct[[= xml::name{"testsuite"}]] suite_view {
  [[= xml::attribute]] std::string_view name;
  [[= xml::attribute]] std::string file;
  [[ = xml::attribute, = xml::name{"tests"} ]] unsigned int total_tests;
  [[ = xml::attribute, = xml::name{"failures"} ]] unsigned int failed = 0;
  [[= xml::attribute]] unsigned int skipped = 0;
  [[= xml::attribute]] unsigned int errors = 0;
  [[= xml::attribute]] double time = 0.0;
  [[= xml::attribute]] std::string_view timestamp;

  [[ = xml::raw, = xml::iter{"testcase", "testcases"},
     = xml::exclude_on_empty ]] std::vector<test_view>
      testcases;
};

void sanitize_xml_field(std::string& text) {
  for (unsigned char c : text)
    if (c < 32 || c >= 128) {
      text = xml_text(text);
      return;
    }
}

}  // namespace

// Serialization is the last use of the report's text fields.
std::string xml_report(suite_xml_log& report) {
  sanitize_xml_field(report.name);
  sanitize_xml_field(report.timestamp);
  const auto bytes = report.file.u8string();
  suite_view view{report.name, xml_text(std::string(bytes.begin(), bytes.end())),
                  report.total_tests, report.failed, report.skipped, report.errors,
                  report.time, report.timestamp, {}};
  view.testcases.reserve(report.testcases.size());
  for (auto& test : report.testcases) {
    sanitize_xml_field(test.test_class);
    sanitize_xml_field(test.name);
    sanitize_xml_field(test.sysout);
    sanitize_xml_field(test.syserr);
    for (auto& entry : test.skip_entries) sanitize_xml_field(entry.message);
    for (auto& entry : test.properties) {
      sanitize_xml_field(entry.name);
      sanitize_xml_field(entry.value);
    }
    for (auto& failure : test.failures) {
      sanitize_xml_field(failure.message);
      failure.cdata.sanitize_xml = true;
    }
    view.testcases.push_back({test.test_class, test.name, test.time, test.file, test.line,
                              test.errors, test.sysout, test.syserr, test.failures,
                              test.skip_entries, test.properties});
  }
  return xml::to_xml(view);
}
}  // namespace annotest
