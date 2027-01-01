struct suite_discovery {
  suite_test suite;
  std::span<const internal_test> tests;
};

// Discovery diagnostics contain only string substitutions. Avoid instantiating
// the general formatting machinery while checking every reflected method.
template <typename... Values>
consteval std::string discovery_format(std::string_view text, const Values&... values) {
  std::array<std::string_view, sizeof...(Values)> arguments{std::string_view(values)...};
  std::string result;
  std::size_t start = 0, argument = 0;
  for (auto position = text.find("{}"); position != std::string_view::npos;
       position = text.find("{}", start)) {
    if (argument == arguments.size()) throw std::logic_error("Invalid discovery diagnostic");
    result += text.substr(start, position - start);
    result += arguments[argument++];
    start = position + 2;
  }
  result += text.substr(start);
  return result;
}
template <std::meta::info Annotation>
consteval void validate_condition() {
  if constexpr (std::meta::has_template_arguments(std::meta::type_of(Annotation))) {
    constexpr auto kind = std::meta::template_of(std::meta::type_of(Annotation));
    if constexpr (kind == ^^enabled_if || kind == ^^disabled_if) {
      using Policy = typename[:std::meta::type_of(Annotation):];
      if constexpr (!std::is_invocable_r_v<bool, decltype(Policy::predicate),
                                           const test_context&> &&
                    !std::is_invocable_r_v<bool, decltype(Policy::predicate)>)
        throw std::logic_error(
            "Execution conditions must return bool and accept no arguments or const test_context&");
    }
  }
}

consteval bool not_has_required_parameter(std::meta::info func) {
  auto params = std::meta::parameters_of(func);
  if (params.size() == 1 && std::meta::type_of(params[0]) == ^^test_context&) return true;
  for (auto arg : params) {
    if (!std::meta::has_default_argument(arg)) return false;
  }

  return true;
}

template <std::meta::info func>
consteval bool not_has_required_parameter() {
  return not_has_required_parameter(func);
}

consteval void validate_test_names(std::span<const internal_test> tests) {
  if (tests.size() < 2) return;
  // Open addressing avoids repeatedly comparing shared prefixes during
  // constant evaluation. Keep the first duplicate in lexical order.
  const auto capacity = 2 * tests.size() + 1;
  std::vector<const char*> names(capacity);
  const char* duplicate = nullptr;
  for (const auto& entry : tests) {
    std::size_t hash = 0;
    for (auto p = entry.name; *p; ++p)
      hash = hash * 31 + static_cast<unsigned char>(*p);
    auto slot = hash % capacity;
    while (names[slot]) {
      if (std::string_view(names[slot]) == entry.name) {
        if (!duplicate || std::string_view(entry.name) < duplicate) duplicate = entry.name;
        break;
      }
      slot = (slot + 1) % capacity;
    }
    names[slot] = entry.name;
  }
  if (duplicate)
    throw std::logic_error(discovery_format("Duplicate test name: {}", duplicate));
}

// Retain the annotated members found by eligibility checking for the full
// basic-discovery pass. Only constant evaluation consumes this metadata.
struct basic_member {
  std::meta::info member, annotation, kind;
};
struct basic_suite {
  std::size_t test_count;
  std::span<const basic_member> annotated;
};

consteval std::optional<basic_suite> basic_test_count(std::meta::info type) {
  if (!expanded_annotations(type).empty()) return std::nullopt;
  std::size_t count = 0;
  std::vector<basic_member> annotated;
  for (auto member : inherited_members(type)) {
    if (std::meta::is_template(member)) return std::nullopt;
    // The three built-in annotations below cannot be composed. Any other
    // annotation goes through extended discovery, which expands it recursively.
    auto annotations = std::meta::annotations_of(member);
    if (annotations.empty()) continue;
    if (!std::meta::is_function(member) || !std::meta::has_identifier(member) ||
        annotations.size() != 1) return std::nullopt;
    auto annotation_type = std::meta::remove_cv(std::meta::type_of(annotations[0]));
    if (annotation_type == ^^test<>) ++count;
    else if (annotation_type != (^^before_each<>) &&
             annotation_type != (^^after_each<>)) return std::nullopt;
    annotated.push_back({member, annotations[0], annotation_type});
  }
  return basic_suite{count, std::define_static_array(annotated)};
}

template <std::meta::info Type>
inline constexpr auto basic_annotations = basic_test_count(Type);

template <std::meta::info type>
consteval suite_discovery get_basic_tests() {
  // Keep the storage in the consumer's constant evaluation. Materializing a
  // second static array of full internal_test records is expensive for GCC.
  static constexpr auto storage = [] {
    struct basic_storage {
      suite_test suite;
      std::array<internal_test, basic_annotations<type>->test_count> tests;
    };
    basic_storage data{};
    std::size_t count = 0;
    auto& result = data.suite;
    result.suite = type;
    result.name = std::define_static_string(std::meta::has_template_arguments(type)
                                              ? std::meta::display_string_of(type)
                                              : std::meta::identifier_of(type));
    if (std::string_view(result.name).empty() ||
        std::string_view(result.name).find_first_of("\r\n\t") != std::string_view::npos)
      throw std::logic_error("Suite names must not contain tabs or line breaks");
    std::vector<std::meta::info> before_hooks, after_hooks;
    for (const auto& [member, annotation, annotation_type] : basic_annotations<type>->annotated) {
      if (!std::meta::is_public(member))
        throw std::logic_error(discovery_format(
            "Annotated test and lifecycle methods must be public: {}",
            std::meta::identifier_of(member)));
      if (std::meta::is_deleted(member))
        throw std::logic_error(discovery_format("Annotated methods must not be deleted: {}",
                                               std::meta::identifier_of(member)));
      if (annotation_type == ^^test<>) {
        auto info = std::meta::extract<test<>>(annotation);
        if (info.repetitions == 0 || info.repetitions > 1000000)
          throw std::logic_error("Test repetitions must be between 1 and 1000000");
        if (!not_has_required_parameter(member))
          throw std::logic_error(discovery_format(
              "Test has required arguments without parameterization: {}",
              std::meta::identifier_of(member)));
        // Avoid instantiating array<T, 0>::operator[] for hook-only fixtures.
        auto& entry = data.tests.data()[count++];
        entry.test = entry.raw_test = member;
        entry.name = std::define_static_string(std::meta::identifier_of(member));
        entry.disabled = info.disabled;
        entry.repetitions = info.repetitions;
      } else {
        if (!not_has_required_parameter(member))
          throw std::logic_error(discovery_format(
              "Lifecycle hooks must not have required arguments: {}",
              std::meta::identifier_of(member)));
        if (annotation_type == ^^before_each<>) {
          before_hooks.push_back(member);
          result.before_each = member;
          result.has_before_each = true;
        } else {
          after_hooks.push_back(member);
          result.after_each = member;
          result.has_after_each = true;
        }
      }
    }
    validate_test_names(data.tests);
    result.before_hooks = std::define_static_array(before_hooks);
    result.after_hooks = std::define_static_array(after_hooks);
    return data;
  }();
  return {storage.suite, storage.tests};
}
