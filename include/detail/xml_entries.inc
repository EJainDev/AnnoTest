export enum class failure_types {
  assertion,
  expectation,
  contract_violation,
  uncaught_exception,
  unknown
};

// XML 1.0 accepts Unicode scalar values, but arbitrary captured bytes need
// a visible representation. Preserve valid UTF-8 and escape each rejected byte.
std::string xml_text(std::string_view text) {
  constexpr std::string_view hex = "0123456789abcdef";
  std::string result;
  result.reserve(text.size());
  auto escape_byte = [&](unsigned char byte) {
    result += "\\x";
    result += hex[byte >> 4];
    result += hex[byte & 15];
  };
  for (std::size_t i = 0; i < text.size();) {
    auto first = static_cast<unsigned char>(text[i]);
    std::size_t length = 1;
    unsigned int value = first;
    unsigned int minimum = 0;
    if (first >= 0xc2 && first <= 0xdf) {
      length = 2;
      value = first & 0x1f;
      minimum = 0x80;
    } else if (first >= 0xe0 && first <= 0xef) {
      length = 3;
      value = first & 0x0f;
      minimum = 0x800;
    } else if (first >= 0xf0 && first <= 0xf4) {
      length = 4;
      value = first & 0x07;
      minimum = 0x10000;
    } else if (first >= 0x80) {
      escape_byte(first);
      ++i;
      continue;
    }
    bool valid = length <= text.size() - i;
    if (valid) {
      for (std::size_t j = 1; j < length; ++j) {
        auto byte = static_cast<unsigned char>(text[i + j]);
        if ((byte & 0xc0) != 0x80) {
          valid = false;
          break;
        }
        value = (value << 6) | (byte & 0x3f);
      }
    }
    valid = valid && value >= minimum && value <= 0x10ffff && !(value >= 0xd800 && value <= 0xdfff);
    const bool xml_character =
        value == 9 || value == 10 || value == 13 || (value >= 0x20 && value <= 0xd7ff) ||
        (value >= 0xe000 && value <= 0xfffd) || (value >= 0x10000 && value <= 0x10ffff);
    if (valid && xml_character) {
      result.append(text.substr(i, length));
      i += length;
    } else {
      escape_byte(first);
      ++i;
    }
  }
  return result;
}

struct failure_cdata {
  std::optional<std::pair<std::string, std::size_t>> location;
  std::string message;
  std::optional<stacktrace_type> stacktrace = capture_stacktrace();
  bool sanitize_xml = false;
  std::optional<std::string> decoded_stacktrace;
};

// Repeated failures at the same call site often have identical frame vectors.
// Keep one symbolization per runner thread and clear it between runs.
struct trace_rendering {
  stacktrace_type frames;
  std::string text;
};
inline auto& trace_cache() {
  static thread_local std::optional<trace_rendering> cache;
  return cache;
}

inline const std::string& render_trace(const stacktrace_type& frames) {
  auto& last_trace = trace_cache();
  if (!last_trace || last_trace->frames != frames)
    last_trace.emplace(frames, std::format("{}", frames));
  return last_trace->text;
}

struct failure_xml_log {
  [[= xml::attribute]] failure_types type;
  [[= xml::attribute]] std::string message;
  // SerialXML escapes raw text, including embedded CDATA terminators.
  [[ = xml::raw, = xml::no_unpack ]] failure_cdata cdata;
  [[ = xml::attribute, = xml::exclude_on_empty ]] std::string phase;
};

struct skipped_xml_log {
  [[= xml::attribute]] std::string message;
};
struct property_xml_log {
  [[= xml::attribute]] std::string name;
  [[= xml::attribute]] std::string value;
};
struct test_xml_log {
  [[ = xml::attribute, = xml::name{"classname"} ]] std::string test_class;
  [[= xml::attribute]] std::string name;
  [[= xml::attribute]] double time;
  [[= xml::attribute]] std::string file;
  [[= xml::attribute]] std::size_t line = 0;
  [[= xml::skip]] bool failed = false;
  [[= xml::attribute]] unsigned int errors;

  [[= xml::name{"system-out"}]] std::string sysout;
  [[= xml::name{"system-err"}]] std::string syserr;

  [[ = xml::raw, = xml::iter{"failure", "failures"},
     = xml::exclude_on_empty ]] std::vector<failure_xml_log>
      failures;
  [[ = xml::raw, = xml::iter{"skipped", "skipped"},
     = xml::exclude_on_empty ]] std::vector<skipped_xml_log>
      skip_entries;
  [[ = xml::iter{"property", "properties"}, = xml::exclude_on_empty ]] std::vector<property_xml_log>
      properties;
};
