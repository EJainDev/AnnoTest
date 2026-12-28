template <typename T, typename Arguments>
auto parameterized_fixture(std::shared_ptr<Arguments> arguments) {
  auto fixture = std::make_shared<fixture_state<T>>();
  fixture->construct = [arguments](test_context& context) {
    context.parameters = print_value(*arguments);
    current_test().parameters = context.parameters;
    record_property("suite_parameters", context.parameters);
    return std::apply(
        [&context = context](auto&&... values) {
          if constexpr (std::is_constructible_v<T, decltype(values)..., test_context&>)
            return std::make_unique<T>(values..., context);
          else
            return std::make_unique<T>(values...);
        },
        *arguments);
  };
  return fixture;
}
template <typename T>
void append_suite(std::vector<execution_suite>& suites, std::string prefix,
                  std::vector<std::string> tags, bool disabled,
                  std::function<std::shared_ptr<fixture_state<T>>()> creator,
                  std::function<std::shared_ptr<fixture_state<T>>()> fresh_creator,
                  execution_conditions conditions) {
  bool parameterized = false;
  template for (constexpr auto annotation : std::define_static_array(expanded_annotations(^^T))) {
    if constexpr (std::meta::has_template_arguments(std::meta::type_of(annotation)) &&
                  std::meta::template_of(std::meta::type_of(annotation)) == ^^parameterize) {
      static constexpr auto source =
          std::meta::extract<typename[:std::meta::type_of(annotation):]>(annotation);
      static_assert(decltype(source)::N > 0,
                    "Suite parameterization must contain at least one case");
      parameterized = true;
      static constexpr auto indices = expansion_indices<decltype(source)::N>();
      template for (constexpr auto index : indices) {
        auto values = std::make_shared<decltype(as_std_tuple(
            source.parameters.template get<index>().params))>(
            as_std_tuple(source.parameters.template get<index>().params));
        auto factory = [values = values] { return parameterized_fixture<T>(values); };
        append_suite_instance<T>(suites, prefix, tags, disabled, factory, factory,
                                 "." + std::to_string(index + 1), conditions);
      }
    } else if constexpr (std::meta::has_template_arguments(std::meta::type_of(annotation)) &&
                         std::meta::template_of(std::meta::type_of(annotation)) ==
                             ^^parameterize_template) {
      static_assert(std::meta::has_template_arguments(^^T),
                    "Typed suite parameters require a class template");
      static constexpr auto groups = std::define_static_array(
          std::meta::template_arguments_of(std::meta::type_of(annotation)));
      static_assert(groups.size() > 0, "Suite parameterization must contain at least one case");
      parameterized = true;
      template for (constexpr auto group : groups) {
        static constexpr auto specialization = std::meta::substitute(
            std::meta::template_of(^^T),
            std::define_static_array(std::meta::template_arguments_of(group)));
        append_suite_instance<typename[:specialization:]>(suites, prefix, tags, disabled, {}, {},
                                                          {}, conditions);
      }
    } else if constexpr (std::meta::has_template_arguments(std::meta::type_of(annotation)) &&
                         std::meta::template_of(std::meta::type_of(annotation)) ==
                             ^^parameter_source) {
      using Source = typename[:std::meta::type_of(annotation):];
      auto cases = std::invoke(Source::provider);
      parameterized = true;
      std::unordered_set<std::string> names;
      unsigned index = 0;
      for (auto&& item : cases) {
        ++index;
        std::string name = std::to_string(index);
        if constexpr (requires { item.name; }) name = item.name;
        check_case_name(name);
        if (!names.insert(name).second)
          throw std::logic_error("Duplicate suite parameter name: " + name);
        auto arguments = [&] {
          if constexpr (requires { item.values; })
            return std::make_shared<std::decay_t<decltype(item.values)>>(item.values);
          else
            return std::make_shared<std::decay_t<decltype(item)>>(item);
        }();
        auto factory = [arguments = arguments] { return parameterized_fixture<T>(arguments); };
        append_suite_instance<T>(suites, prefix, tags, disabled, factory, factory, "." + name,
                                 conditions);
      }
      if (!index) throw std::logic_error("Suite parameter source returned no cases");
    }
  }
  if (!parameterized)
    append_suite_instance<T>(suites, std::move(prefix), std::move(tags), disabled,
                             std::move(creator), std::move(fresh_creator), {},
                             std::move(conditions));
}
