module;

#include <cstdio>

#include "../annotest_platform.h"

module annotest;

import std;

namespace annotest {

runner_options parse_options(int argc, char** argv) {
#ifdef _WIN32
  auto utf8 = annotest_platform::utf8_arguments(argc, argv);
  std::vector<char*> arguments;
  if (!utf8.empty()) {
    for (auto& argument : utf8) arguments.push_back(argument.data());
    argv = arguments.data();
  }
#endif
  runner_options options;
  // Environment options are parsed before command-line options.
  std::vector<std::string> environment_arguments;
  std::vector<char*> combined_arguments;
  if (argc > 0 && argv && argv[0]) {
    environment_arguments.emplace_back(argv[0]);
    for (const auto& [variable, option] :
         std::initializer_list<std::pair<const char*, const char*>>{
             {"ANNOTEST_FILTER", "--filter"},
             {"ANNOTEST_EXCLUDE", "--exclude"},
             {"ANNOTEST_TAG", "--tag"},
             {"ANNOTEST_EXCLUDE_TAG", "--exclude-tag"},
             {"ANNOTEST_XML_OUTPUT", "--xml-output"},
             {"ANNOTEST_JSON_OUTPUT", "--json-output"},
             {"ANNOTEST_REPEAT", "--repeat"},
             {"ANNOTEST_SEED", "--seed"},
             {"ANNOTEST_JOBS", "--jobs"},
             {"ANNOTEST_TIMEOUT", "--timeout"},
             {"ANNOTEST_SHARD_COUNT", "--shard-count"},
             {"ANNOTEST_SHARD_INDEX", "--shard-index"}})
      if (const char* value = std::getenv(variable))
        environment_arguments.emplace_back(std::string(option) + "=" + value);
    for (const auto& [variable, option] :
         std::initializer_list<std::pair<const char*, const char*>>{
             {"ANNOTEST_BRIEF", "--brief"},
             {"ANNOTEST_BREAK_ON_FAILURE", "--break-on-failure"},
             {"ANNOTEST_SHUFFLE", "--shuffle"},
             {"ANNOTEST_FAIL_FAST", "--fail-fast"},
             {"ANNOTEST_RUN_DISABLED", "--run-disabled"},
             {"ANNOTEST_ISOLATE", "--isolate"}})
      if (const char* value = std::getenv(variable))
        environment_arguments.emplace_back(std::string(option) + "=" + value);
    for (auto& argument : environment_arguments) combined_arguments.push_back(argument.data());
    for (int i = 1; i < argc; ++i) combined_arguments.push_back(argv[i]);
    argc = combined_arguments.size();
    argv = combined_arguments.data();
  }
  bool show_help = false;
  bool xml_seen = false;
  int environment_count = environment_arguments.size();
  auto error = [&](std::string_view message) {
    std::println(std::cerr, "Error: {}\nUse --help for usage.", message);
    options.should_exit = true;
    options.exit_code = 1;
  };
  auto is_option = [](std::string_view value) { return value.size() > 1 && value.front() == '-'; };
  auto take_tests = [&](int& index, std::string_view attached, bool has_attached) {
    if (has_attached) {
      if (attached.empty()) {
        error("--test-name requires a nonempty test name");
        return;
      }
      options.test_names.emplace_back(attached);
    }
    auto previous_size = options.test_names.size();
    while (index + 1 < argc && argv[index + 1] && !is_option(argv[index + 1])) {
      std::string_view name = argv[++index];
      if (name.empty()) {
        error("--test-name requires a nonempty test name");
        return;
      }
      options.test_names.emplace_back(name);
    }
    if (!has_attached && options.test_names.size() == previous_size) {
      error("--test-name requires at least one test name");
    }
  };
  auto take_xml = [&](int& index, std::string_view attached, bool has_attached) {
    if (xml_seen) {
      error("--xml-output may only be specified once");
      return;
    }
    xml_seen = true;
    if (!has_attached) {
      if (index + 1 >= argc || !argv[index + 1] || is_option(argv[index + 1])) {
        error("--xml-output requires a file path");
        return;
      }
      attached = argv[++index];
    }
    if (attached.empty()) {
      error("--xml-output requires a nonempty file path");
      return;
    }
    options.xml_output = attached;
  };

  for (int i = 1; i < argc && !options.should_exit; ++i) {
    if (!argv || !argv[i]) {
      error("Invalid command-line argument");
      break;
    }
    if (i == environment_count) xml_seen = false;
    std::string_view arg = argv[i];
#ifdef _WIN32
    if (arg.starts_with("--annotest-death-name=")) {
      auto value = arg.substr(std::string_view("--annotest-death-name=").size());
      std::string name;
      bool valid = !value.empty() && value.size() % 2 == 0;
      for (std::size_t offset = 0; valid && offset < value.size(); offset += 2) {
        unsigned byte = 0;
        auto [end, ec] =
            std::from_chars(value.data() + offset, value.data() + offset + 2, byte, 16);
        valid = ec == std::errc{} && end == value.data() + offset + 2 && byte != 0;
        name += static_cast<char>(byte);
      }
      if (valid)
        options.test_names.emplace_back(name);
      else
        error("Invalid death-test child name");
      continue;
    }
    if (arg.starts_with("--annotest-death-child=")) {
      auto value = arg.substr(std::string_view("--annotest-death-child=").size());
      auto separator = value.find(':');
      std::uintptr_t handle = 0;
      auto first = value.substr(0, separator);
      auto second =
          separator == std::string_view::npos ? std::string_view{} : value.substr(separator + 1);
      auto [end2, ec2] = std::from_chars(second.data(), second.data() + second.size(), handle);
      if (ec2 != std::errc{} || end2 != second.data() + second.size() || handle == 0 ||
          !annotest_platform::configure_death_child(first, handle)) {
        error("Invalid death-test child arguments");
      }
      continue;
    }
#endif
    if (arg == "--") {
      if (i + 1 < argc) error("Positional arguments are not supported");
      break;
    }
    if (arg.starts_with("--")) {
      auto equal = arg.find('=');
      auto name = arg.substr(0, equal);
      bool has_value = equal != std::string_view::npos;
      auto value = has_value ? arg.substr(equal + 1) : std::string_view{};
      auto take_value = [&]() -> std::string_view {
        if (!has_value) {
          if (i + 1 >= argc || !argv[i + 1] || is_option(argv[i + 1])) {
            error(std::format("{} requires a value", name));
            return {};
          }
          value = argv[++i];
        }
        if (value.empty()) error(std::format("{} requires a nonempty value", name));
        return value;
      };
      auto integer = [&](unsigned& target, bool zero = false) {
        auto text = take_value();
        unsigned parsed = 0;
        auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), parsed);
        if (ec != std::errc{} || end != text.data() + text.size() || (!zero && !parsed))
          error(
              std::format("{} requires {}integer", name, zero ? "a nonnegative " : "a positive "));
        else
          target = parsed;
      };
      if (name == "--json-output") {
        options.json_output = take_value();
      } else if (name == "--filter" || name == "--exclude" || name == "--tag" ||
                 name == "--exclude-tag") {
        auto text = take_value();
        auto& destination = name == "--filter"    ? options.includes
                            : name == "--exclude" ? options.excludes
                            : name == "--tag"     ? options.include_tags
                                                  : options.exclude_tags;
        destination.emplace_back(text);
      } else if (name == "--repeat")
        integer(options.repeat);
      else if (name == "--seed") {
        integer(options.seed, true);
        options.seed_given = true;
        options.shuffle = true;
      } else if (name == "--jobs")
        integer(options.jobs);
      else if (name == "--shard-count")
        integer(options.shard_count);
      else if (name == "--shard-index")
        integer(options.shard_index, true);
      else if (name == "--timeout") {
        auto text = take_value();
        double parsed = 0;
        auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), parsed);
        if (ec != std::errc{} || end != text.data() + text.size() || !std::isfinite(parsed) ||
            parsed <= 0)
          error("--timeout requires positive finite seconds");
        else
          options.timeout_seconds = parsed;
      } else if (name == "--worker-repetition") {
        integer(options.worker_repetition, true);
      } else if (name == "--worker-result") {
        options.worker_result = take_value();
        options.worker = true;
      } else if (name == "--run-disabled" || name == "--shuffle" || name == "--fail-fast" ||
                 name == "--isolate" || name == "--brief" || name == "--capture" ||
                 name == "--no-capture" ||
                 name == "--break-on-failure") {
        bool enabled = true;
        if (has_value) {
          if (value != "0" && value != "1") error(std::format("{} accepts only 0 or 1", name));
          enabled = value == "1";
        }
        if (name == "--run-disabled")
          options.run_disabled = enabled;
        else if (name == "--shuffle")
          options.shuffle = enabled;
        else if (name == "--brief")
          options.brief = enabled;
        else if (name == "--capture" || name == "--no-capture")
          options.capture = name == "--capture" ? enabled : !enabled;
        else if (name == "--break-on-failure")
          options.break_on_failure = enabled;
        else if (name == "--fail-fast")
          options.fail_fast = enabled;
        else
          options.isolate = enabled;
      } else if (name == "--list" || name == "--list-json" || name == "--help") {
        if (has_value) {
          error(std::format("{} does not accept a value", name));
        } else if (name == "--list" || name == "--list-json") {
          options.list_tests = true;
          options.list_json |= name == "--list-json";
        } else {
          show_help = true;
        }
      } else if (name == "--test-name") {
        take_tests(i, value, has_value);
      } else if (name == "--xml-output") {
        take_xml(i, value, has_value);
      } else {
        error(std::format("Unknown option: {}", name));
      }
    } else if (is_option(arg)) {
      for (std::size_t position = 1; position < arg.size() && !options.should_exit; ++position) {
        char option = arg[position];
        if (option == 'l') {
          options.list_tests = true;
        } else if (option == 'h') {
          show_help = true;
        } else if (option == 't') {
          auto value = arg.substr(position + 1);
          bool has_value = !value.empty();
          if (value.starts_with('=')) value.remove_prefix(1);
          take_tests(i, value, has_value);
          break;
        } else {
          error(std::format("Unknown option: -{}", option));
        }
      }
    } else {
      error(std::format("Unexpected positional argument: {}", arg));
    }
  }

  if (!options.xml_output.empty() && !options.json_output.empty()) {
    auto destination = [](const std::string& name) {
      return std::filesystem::path(std::u8string(name.begin(), name.end()));
    };
    auto xml = destination(options.xml_output);
    auto json = destination(options.json_output);
    std::error_code ec;
    // equivalent handles hard links. Resolve the parent even for new files.
    auto resolved = [](const std::filesystem::path& path) {
      std::error_code error;
      auto absolute = std::filesystem::absolute(path, error);
      if (error) return path;
      auto canonical = std::filesystem::weakly_canonical(absolute, error);
      return error ? absolute.lexically_normal() : canonical;
    };
    if (std::filesystem::equivalent(xml, json, ec) || resolved(xml) == resolved(json))
      error("--xml-output and --json-output require different files");
  }
  if (options.shard_index >= options.shard_count)
    error("--shard-index must be less than --shard-count");
  if (options.jobs > 256 || options.repeat > 1000000)
    error("Execution count exceeds supported limit");
  if (show_help && !options.should_exit) {
    auto program = argc > 0 && argv && argv[0] ? argv[0] : "tests";
    std::println(
        "AnnoTest Based Tests\n"
        "Usage: {} [OPTIONS]\n\n"
        "Options:\n"
        "  -h, --help                  Show this help and exit\n"
        "  -l, --list                  List all available tests\n"
        "      --list-json            List test metadata as JSON\n"
        "  -t, --test-name NAME...     Run fully qualified test names (repeatable)\n"
        "      --xml-output FILE      Write an XML report to this file\n"
        "      --filter GLOB          Include matching fully qualified names (repeatable)\n"
        "      --exclude GLOB         Exclude matching names (repeatable)\n"
        "      --tag TAG              Include tagged tests (repeatable)\n"
        "      --exclude-tag TAG      Exclude tagged tests (repeatable)\n"
        "      --run-disabled         Execute disabled tests\n"
        "      --repeat N             Repeat selected cases\n"
        "      --shuffle [--seed N]   Shuffle with a reproducible seed\n"
        "      --json-output FILE    Write JSON results\n"
        "      --brief               Print failures only\n"
        "      --capture             Record in-process output (automatic for reports/listeners)\n"
        "      --no-capture          Stream in-process output even with reports/listeners\n"
        "      --break-on-failure    Trigger a debugger breakpoint\n"
        "      --fail-fast            Stop scheduling after a failure\n"
        "      --shard-count N --shard-index I  Select deterministic shard (zero based)\n"
        "      --timeout SECONDS      Hard deadline per case using a subprocess\n"
        "      --isolate              Execute every case in a subprocess\n"
        "      --jobs N               Execute up to N subprocesses concurrently",
        program);
    options.should_exit = true;
  }
  return options;
}


}  // namespace annotest
