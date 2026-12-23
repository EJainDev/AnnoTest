// Gets all required information from the testing class
template <std::meta::info Suite>
consteval auto get_extended_tests() {
  static constexpr auto members = std::define_static_array(inherited_members(Suite));
  static constexpr auto suite_annotations = std::define_static_array(expanded_annotations(Suite));

  std::vector<std::meta::info> before_hooks, after_hooks, before_all_hooks, after_all_hooks;
  std::vector<const char*> suite_tags;
  suite_test result;
  result.suite = Suite;
  result.name = std::define_static_string(std::meta::has_template_arguments(Suite)
                                              ? std::meta::display_string_of(Suite)
                                              : std::meta::identifier_of(Suite));
  template for (constexpr auto a : suite_annotations) {
    validate_condition<a>();
    if constexpr (std::meta::has_template_arguments(std::meta::type_of(a)) &&
                  std::meta::template_of(std::meta::type_of(a)) == ^^suite) {
      constexpr auto info = std::meta::extract<typename[:std::meta::type_of(a):]>(a);
      result.disabled = info.disabled;
      result.lifecycle = info.lifecycle;
      if (!info.is_empty()) result.name = std::define_static_string(std::string_view(info.name));
    }
    if constexpr (std::meta::has_template_arguments(std::meta::type_of(a)) &&
                  std::meta::template_of(std::meta::type_of(a)) == ^^tag) {
      suite_tags.push_back(std::meta::extract<typename[:std::meta::type_of(a):]>(a).name);
    }
    if constexpr (std::is_same_v<std::remove_cv_t<typename[:std::meta::type_of(a):]>, timeout>)
      result.timeout_seconds = std::meta::extract<timeout>(a).seconds;
  }
  template for (constexpr auto a : suite_annotations) {
    if constexpr (std::meta::has_template_arguments(std::meta::type_of(a)) &&
                  std::meta::template_of(std::meta::type_of(a)) == ^^suite_name_generator) {
      using Policy = typename[:std::meta::type_of(a):];
      result.name = std::define_static_string(Policy::generate(std::string_view(result.name)));
    }
  }
  result.tags = std::define_static_array(suite_tags);

  if (std::string_view(result.name).empty() ||
      std::string_view(result.name).find_first_of("\r\n\t") != std::string_view::npos) {
    throw std::logic_error("Suite names must not contain tabs or line breaks");
  }
  std::vector<internal_test> children;
  children.reserve(members.size());

  template for (constexpr auto m : members) {
    bool test_found = false;
    bool lifecycle_found = false;
    bool before_found = false, after_found = false;

    // GCC exposes function-template annotations only through a specialization.
    // Test templates therefore require defaults (as documented); ordinary
    // templates without defaults must not make an otherwise valid suite fail.
    // Guard against auto-generated constructors and destructors.
    if constexpr (std::meta::has_identifier(m) &&
                  (std::meta::is_function(m) ||
                   (std::meta::is_template(m) &&
                    std::meta::can_substitute(
                        m, std::define_static_array(std::vector<std::meta::info>{}))))) {
      static constexpr auto member =
          (std::meta::is_function(m)
               ? m
               : std::meta::substitute(m,
                                       std::define_static_array(std::vector<std::meta::info>{})));
      static constexpr auto annotations = std::define_static_array(expanded_annotations(member));

      std::vector<const char*> test_tags(suite_tags);
      internal_test current_test{};
      current_test.timeout_seconds = result.timeout_seconds;
      current_test.test = member;
      current_test.raw_test = m;
      current_test.parameterized = false;
      current_test.num_parameterizations = 0;

      template for (constexpr auto a : annotations) {
        validate_condition<a>();
        if constexpr (std::is_same_v<std::remove_cv_t<typename[:std::meta::type_of(a):]>, timeout>)
          current_test.timeout_seconds = std::meta::extract<timeout>(a).seconds;
        if constexpr (std::is_same_v<std::remove_cv_t<typename[:std::meta::type_of(a):]>,
                                     before_all> ||
                      std::is_same_v<std::remove_cv_t<typename[:std::meta::type_of(a):]>,
                                     after_all>) {
          if (lifecycle_found || test_found)
            throw std::logic_error("Suite hooks cannot share test or lifecycle annotations");
          if (!std::meta::is_static_member(member))
            throw std::logic_error("Suite hooks must be static methods");
          lifecycle_found = true;
          if constexpr (std::is_same_v<std::remove_cv_t<typename[:std::meta::type_of(a):]>,
                                       before_all>)
            before_all_hooks.push_back(member);
          else
            after_all_hooks.push_back(member);
        }
        if constexpr (std::meta::has_template_arguments(std::meta::type_of(a))) {
          constexpr auto t = std::meta::template_of(std::meta::type_of(a));

          if constexpr (t == ^^test) {
            if (lifecycle_found) {
              throw std::logic_error(
                  discovery_format("Cannot have a `test` annotation on a lifecycle "
                              "(before_each or after_each) method. Method name: {}",
                              std::meta::identifier_of(m)));
            }

            auto test_info = std::meta::extract<typename[:std::meta::type_of(a):]>(a);
            current_test.disabled = result.disabled || test_info.disabled;
            if (test_info.repetitions == 0 || test_info.repetitions > 1000000)
              throw std::logic_error("Test repetitions must be between 1 and 1000000");
            current_test.repetitions = test_info.repetitions;

            current_test.name = !test_info.is_empty()
                                    ? std::define_static_string(std::string_view(test_info.name))
                                    : std::define_static_string(std::meta::identifier_of(m));
            test_found = true;
          } else if constexpr (t == ^^before_each) {
            if (lifecycle_found && !before_found && !after_found)
              throw std::logic_error("Suite hooks cannot share test or lifecycle annotations");
            if (before_found) {
              throw std::logic_error(discovery_format(
                  "Duplicate before_each annotation detected. First one at {} and second one at {}",
                  std::meta::identifier_of(result.before_each), std::meta::identifier_of(m)));
            } else if (test_found) {
              throw std::logic_error(
                  discovery_format("before_each cannot be declared on a `test` method or `suite` class. "
                              "Test/Suite name: {}",
                              std::meta::identifier_of(m)));
            }

            lifecycle_found = true;
            before_found = true;
            before_hooks.push_back(member);
            result.before_each = m;
            result.has_before_each = true;
          } else if constexpr (t == ^^after_each) {
            if (lifecycle_found && !before_found && !after_found)
              throw std::logic_error("Suite hooks cannot share test or lifecycle annotations");
            if (after_found) {
              throw std::logic_error(discovery_format(
                  "Duplicate after_each annotation detected. First one at {} and second one at {}",
                  std::meta::identifier_of(result.after_each), std::meta::identifier_of(m)));
            } else if (test_found) {
              throw std::logic_error(
                  discovery_format("after_each cannot be declared on a `test` method. Method name: {}",
                              std::meta::identifier_of(m)));
            }
            lifecycle_found = true;
            after_found = true;
            after_hooks.push_back(member);
            result.after_each = m;
            result.has_after_each = true;
          } else if constexpr (t == ^^parameterize || t == ^^parameterize_template ||
                               t == ^^parameterize_dual) {
            current_test.parameterization_type =
                t == ^^parameterize
                    ? parameterization_types::Value
                    : (t == ^^parameterize_template ? parameterization_types::Template
                                                    : parameterization_types::Dual);
            current_test.parameterize_annotation = a;
            current_test.parameterized = true;
            using AnnoType = typename[:std::meta::type_of(a):];
            current_test.num_parameterizations = AnnoType::N;
          } else if constexpr (t == ^^tag) {
            test_tags.push_back(std::meta::extract<typename[:std::meta::type_of(a):]>(a).name);
          } else if constexpr (t == ^^parameter_source || t == ^^test_factory) {
            current_test.runtime_parameters = t == ^^parameter_source;
            current_test.dynamic = t == ^^test_factory;
            current_test.parameterize_annotation = a;
          } else if constexpr (t == ^^requires_os) {
            current_test.has_requires_os = true;
            current_test.requires_os_annotation = a;
          } else if constexpr (t == ^^disallows_os) {
            current_test.has_disallows_os = true;
            current_test.disallows_os_annotation = a;
          }
        }
      }

      if (test_found) {
        bool own_generator = false;
        template for (constexpr auto a : annotations) {
          if constexpr (std::meta::has_template_arguments(std::meta::type_of(a)) &&
                        std::meta::template_of(std::meta::type_of(a)) == ^^name_generator) {
            using Policy = typename[:std::meta::type_of(a):];
            current_test.name =
                std::define_static_string(Policy::generate(std::string_view(current_test.name)));
            own_generator = true;
          }
        }
        if (!own_generator) {
          template for (constexpr auto a : suite_annotations) {
            if constexpr (std::meta::has_template_arguments(std::meta::type_of(a)) &&
                          std::meta::template_of(std::meta::type_of(a)) == ^^name_generator) {
              using Policy = typename[:std::meta::type_of(a):];
              current_test.name =
                  std::define_static_string(Policy::generate(std::string_view(current_test.name)));
            }
          }
        }
        if (std::string_view(current_test.name).empty())
          throw std::logic_error("Test names must not be empty");
      }
      if (test_found || lifecycle_found) {
        if (!std::meta::is_public(m)) {
          throw std::logic_error(
              discovery_format("Annotated test and lifecycle methods must be public: {}",
                          std::meta::identifier_of(m)));
        }
        if (std::meta::is_deleted(member)) {
          throw std::logic_error(discovery_format("Annotated methods must not be deleted: {}",
                                             std::meta::identifier_of(m)));
        }
        if (lifecycle_found && !not_has_required_parameter<member>()) {
          throw std::logic_error(discovery_format("Lifecycle hooks must not have required arguments: {}",
                                             std::meta::identifier_of(m)));
        }
      }
      if (test_found) {
        if (!current_test.parameterized && !current_test.runtime_parameters &&
            !current_test.dynamic && !not_has_required_parameter<member>()) {
          throw std::logic_error(discovery_format(
              "Test has required arguments without parameterization: {}", current_test.name));
        }
        if (current_test.parameterized && current_test.num_parameterizations == 0) {
          throw std::logic_error(discovery_format(
              "Test parameterization must contain at least one case: {}", current_test.name));
        }
        if (std::string_view(current_test.name).find_first_of("\r\n\t") != std::string_view::npos) {
          throw std::logic_error("Test names must not contain tabs or line breaks");
        }
        if (current_test.timeout_seconds < 0 || !std::isfinite(current_test.timeout_seconds))
          throw std::logic_error("Test timeout must be finite and nonnegative");
        current_test.tags = std::define_static_array(test_tags);
        children.emplace_back(current_test);
      }
    }
  }

  validate_test_names(children);

  // Base names are selection aliases for parameterized tests. Reserve them
  // alongside concrete case names so every filter has exactly one meaning.
  // Two concrete names can coincide only when their bases coincide (already
  // rejected above). Check base aliases against canonical decimal suffixes
  // directly, instead of constructing and comparing every expanded name.
  for (const auto& child : children) {
    if (!child.parameterized) continue;
    const auto base = std::string_view(child.name);
    const auto limit = static_cast<std::size_t>(child.num_parameterizations);
    std::size_t first_collision = limit + 1;
    const char* collision = nullptr;
    for (const auto& alias : children) {
      auto name = std::string_view(alias.name);
      if (!name.starts_with(base) || name.size() <= base.size() + 1 ||
          name[base.size()] != '.') continue;
      auto suffix = name.substr(base.size() + 1);
      if (suffix.front() < '1' || suffix.front() > '9') continue;
      std::size_t index = 0;
      bool valid = true;
      for (char digit : suffix) {
        if (digit < '0' || digit > '9' || index > limit / 10 ||
            index * 10 + (digit - '0') > limit) {
          valid = false;
          break;
        }
        index = index * 10 + (digit - '0');
      }
      if (valid && index < first_collision) {
        first_collision = index;
        collision = alias.name;
      }
    }
    if (collision)
      throw std::logic_error(discovery_format("Duplicate expanded test name: {}", collision));
  }

  result.before_hooks = std::define_static_array(before_hooks);
  result.after_hooks = std::define_static_array(after_hooks);
  result.before_all_hooks = std::define_static_array(before_all_hooks);
  result.after_all_hooks = std::define_static_array(after_all_hooks);
  return suite_discovery{result, std::define_static_array(children)};
}

template <std::meta::info Suite>
consteval auto get_tests() {
  static constexpr auto discovery = [] {
    if constexpr (basic_annotations<Suite>)
      return get_basic_tests<Suite>();
    else
      return get_extended_tests<Suite>();
  }();
  return discovery;
}
