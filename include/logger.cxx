export module annotest:logger;

import std;
import :diagnostics;

import :exceptions;

import serial_xml;

namespace xml = serial_xml;

namespace annotest {
// clang-format off
#include "detail/xml_entries.inc"
#include "detail/listeners.inc"
#include "detail/test_context.inc"
#include "detail/suite_log.inc"
#include "detail/failure_capture.inc"
// clang-format on
}  // namespace annotest

namespace std {
template <>
struct formatter<annotest::failure_cdata> : formatter<std::string> {
  constexpr auto format(const annotest::failure_cdata& cdata, auto& ctx) const {
    std::string formatted_cdata;

    if (cdata.location.has_value()) {
      formatted_cdata +=
          std::format("Location: {}:{}\n", cdata.location->first, cdata.location->second);
    }

    formatted_cdata += std::format("Message: {}\n", cdata.message);

    if (cdata.decoded_stacktrace) {
      formatted_cdata += "Stacktrace:\n" + *cdata.decoded_stacktrace + "\n";
    } else if (cdata.stacktrace.has_value()) {
      formatted_cdata += "Stacktrace:\n";
      formatted_cdata += annotest::render_trace(*cdata.stacktrace);
      formatted_cdata += '\n';
    }

    if (cdata.sanitize_xml) formatted_cdata = annotest::xml_text(formatted_cdata);
    return formatter<std::string>::format(formatted_cdata, ctx);
  }
};

template <>
struct formatter<annotest::failure_types> : formatter<std::string> {
  constexpr auto format(const annotest::failure_types& type, auto& ctx) const {
    std::string type_str;
    switch (type) {
      case annotest::failure_types::assertion:
        type_str = "assertion";
        break;
      case annotest::failure_types::expectation:
        type_str = "expectation";
        break;
      case annotest::failure_types::contract_violation:
        type_str = "contract_violation";
        break;
      case annotest::failure_types::uncaught_exception:
        type_str = "uncaught_exception";
        break;
      case annotest::failure_types::unknown:
        type_str = "unknown";
        break;
    }
    return formatter<std::string>::format(type_str, ctx);
  }
};
}  // namespace std
namespace annotest {
void sanitize_xml_field(std::string& text) {
  for (unsigned char c : text)
    if (c < 32 || c >= 128) {
      text = xml_text(text);
      return;
    }
}

// Serialization is the last use of the report's text fields.
std::string xml_report(suite_xml_log& report) {
  sanitize_xml_field(report.name);
  sanitize_xml_field(report.timestamp);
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
  }
  return xml::to_xml(report);
}
}  // namespace annotest
