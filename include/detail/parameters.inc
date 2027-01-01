template <auto test_name, auto i>
consteval auto get_parameterized_test_name() {
  return std::define_static_string(std::string(test_name) + "." + to_string(i + 1));
}

struct parameter_data {
  const void* values;
  std::string (*describe)(const void*);
};

// An explicit reference also avoids GCC dropping the reference when deducing
// decltype(auto) directly from a class template parameter object.
template <auto Parameter>
inline constexpr const std::remove_cv_t<decltype(Parameter)>& parameter_object = Parameter;

template <auto Parameter>
consteval decltype(auto) stored_parameter() {
  if constexpr (std::is_class_v<decltype(Parameter)> || std::is_union_v<decltype(Parameter)>)
    return (parameter_object<Parameter>);
  else
    return Parameter;
}

template <auto Parameters>
consteval auto parameter_storage() {
  // Materialize scalar NTTPs directly.
  // Preserve references to class parameter objects whose identity is observable.
  return []<std::size_t... Is>(std::index_sequence<Is...>) {
    return std::tuple<decltype(stored_parameter<Parameters.template get<Is>()>())...>{
        stored_parameter<Parameters.template get<Is>()>()...};
  }(std::make_index_sequence<std::remove_cv_t<decltype(Parameters)>::size()>{});
}

std::string format_parameter_list(std::span<const std::string> fields);

template <typename Values>
std::string print_parameters(const Values& values) {
  // Diagnostics use the same owning tuple types as the original invocation.
  return std::apply(
      [](const auto&... args) {
        // Built-in numeric tuples have no user-defined formatter to preserve.
        // Keep their default tuple syntax without instantiating tuple parsing.
        if constexpr (((std::is_arithmetic_v<std::remove_cvref_t<decltype(args)>> &&
                        std::formattable<std::remove_cvref_t<decltype(args)>, char> &&
                        !std::same_as<std::remove_cvref_t<decltype(args)>, char>) && ...)) {
          std::array<std::string, sizeof...(args)> fields{print_value(args)...};
          return format_parameter_list(fields);
        } else {
          return print_value(std::tuple{args...});
        }
      },
      values);
}

template <typename Values>
std::string describe_parameters(const void* data) {
  return print_parameters(*static_cast<const Values*>(data));
}

template <auto Parameters>
// Bloomberg Clang emits zero-filled storage for a static local in a consteval function.
inline constexpr auto parameter_values = parameter_storage<Parameters>();

// Values specialize only static storage, not executable invocation code.
template <auto Parameters>
consteval parameter_data describe_parameter_data() {
  constexpr auto& values = parameter_values<Parameters>;
  using Values = std::remove_cvref_t<decltype(values)>;
  return {&values, describe_parameters<Values>};
}

template <typename Value>
decltype(auto) parameter_argument(const Value& value) {
  // Class NTTPs are const lvalues; scalar NTTPs are prvalues. Preserve those
  // categories when reading values from storage (including int&& arguments).
  if constexpr (std::is_class_v<Value> || std::is_union_v<Value>)
    return (value);
  else
    return Value(value);
}

template <auto Method, typename T, typename Values>
void invoke_parameter_method(void* object, const void* data) {
  if constexpr (std::tuple_size_v<Values> == 0) {
    invoke_test_method<Method, T>(object);
  } else {
    const auto& values = *static_cast<const Values*>(data);
    current_test().parameters = print_parameters(values);
    record_property("parameters", current_test().parameters);
    std::apply(
        [&](const auto&... args) {
          static_cast<T*>(object)->[:Method:](parameter_argument(args)...);
        },
        values);
  }
}

struct parameter_invocation {
  parameter_data parameters;
  void (*invoke)(void*, const void*);
};

std::string parameter_case_name(std::string_view base, int index);

template <auto Method, typename T, auto Parameters>
consteval parameter_invocation describe_parameter_invocation() {
  using Values = decltype(parameter_storage<Parameters>());
  return {describe_parameter_data<Parameters>(), invoke_parameter_method<Method, T, Values>};
}

template <auto Suite, typename T>
int execute_parameter_fixture(fixture_state<T>& fixture, const parameter_invocation& test,
                              std::string_view name) {
  struct callbacks {
    fixture_state<T>* fixture;
    const parameter_invocation* test;
  } actions{&fixture, &test};
  return execute_test(
      &actions, name,
      [](void* p) {
        auto& a = *static_cast<callbacks*>(p);
        a.test->invoke(a.fixture->value.get(), a.test->parameters.values);
      },
      [](void* p) { begin_fixture<Suite>(*static_cast<callbacks*>(p)->fixture); },
      [](void* p) { end_fixture<Suite>(*static_cast<callbacks*>(p)->fixture); });
}

template <auto Suite, internal_test Test>
int run_parameterized_test(auto& s, int parameterize_target_idx) {
  using Annotation = typename[:std::meta::type_of(Test.parameterize_annotation):];
  static constexpr auto parameterize_struct =
      std::meta::extract<Annotation>(Test.parameterize_annotation);
  static constexpr auto indices = expansion_indices<Annotation::N>();
  using T = std::remove_reference_t<decltype(*s.value)>;
  static constexpr auto cases = [] {
    std::array<parameter_invocation, Annotation::N> result{};
    template for (constexpr auto i : indices) {
      constexpr auto parameters = parameterize_struct.parameters.template get<i>().params;
      result[i] = describe_parameter_invocation<Test.test, T, parameters>();
    }
    return result;
  }();
  if (parameterize_target_idx < 0 || parameterize_target_idx >= cases.size()) return 0;
  static constexpr auto base_name = Test.name;
  auto name = parameter_case_name(base_name, parameterize_target_idx);
  return execute_parameter_fixture<Suite>(s, cases[parameterize_target_idx], name);
}

template <auto Suite, internal_test Test>
int run_parameterized_template_test(auto& s, int parameterize_target_idx) {
  int status_code = 0;

  static constexpr auto template_args_list = std::define_static_array(
      std::meta::template_arguments_of(std::meta::type_of(Test.parameterize_annotation)));
  using Annotation = typename[:std::meta::type_of(Test.parameterize_annotation):];
  static constexpr auto indices = expansion_indices<Annotation::N>();

  static constexpr auto name = Test.name;

  template for (constexpr auto i : indices) {
    static constexpr auto template_args =
        std::define_static_array(std::meta::template_arguments_of(template_args_list[i]));

    static constexpr auto test_name = get_parameterized_test_name<name, i>();

    // Each index is unique. Avoid jumps out of an expansion statement,
    // which crash Bloomberg Clang f72d85e5 during optimized code generation.
    if (i == parameterize_target_idx) {
      static constexpr auto specialization = std::meta::substitute(Test.raw_test, template_args);
      status_code = run_test<Suite, specialization>(s, test_name);
    }
  }

  return status_code;
}

template <auto Suite, internal_test Test>
int run_parameterized_dual_test(auto& s, int parameterize_target_idx) {
  using Annotation = typename[:std::meta::type_of(Test.parameterize_annotation):];
  static constexpr auto parameterize_struct =
      std::meta::extract<Annotation>(Test.parameterize_annotation);

  static constexpr auto template_args_list = std::define_static_array(
      std::meta::template_arguments_of(std::meta::type_of(Test.parameterize_annotation)));
  static constexpr auto idx_sequence = expansion_indices<parameterize_struct.N>();
  using T = std::remove_reference_t<decltype(*s.value)>;
  static constexpr auto cases = [] {
    std::array<parameter_invocation, Annotation::N> result{};
    template for (constexpr auto i : idx_sequence) {
      constexpr auto template_args = std::define_static_array(std::meta::template_arguments_of(
          std::meta::template_arguments_of(template_args_list[i])[0]));
      constexpr auto parameters = parameterize_struct.sets.template get<i>().params.params;
      constexpr auto specialization = std::meta::substitute(Test.raw_test, template_args);
      result[i] = describe_parameter_invocation<specialization, T, parameters>();
    }
    return result;
  }();
  if (parameterize_target_idx < 0 || parameterize_target_idx >= cases.size()) return 0;
  static constexpr auto base_name = Test.name;
  auto name = parameter_case_name(base_name, parameterize_target_idx);
  return execute_parameter_fixture<Suite>(s, cases[parameterize_target_idx], name);
}

template <internal_test Test>
std::string parameter_description(int index) {
  using annotation = typename[:std::meta::type_of(Test.parameterize_annotation):];
  std::string result;
  if constexpr (Test.parameterization_type == parameterization_types::Value ||
                Test.parameterization_type == parameterization_types::Dual) {
    static constexpr auto source = std::meta::extract<annotation>(Test.parameterize_annotation);
    static constexpr auto indices = expansion_indices<annotation::N>();
    static constexpr auto cases = [] {
      std::array<parameter_data, annotation::N> output{};
      template for (constexpr auto i : indices) {
        if constexpr (Test.parameterization_type == parameterization_types::Value)
          output[i] = describe_parameter_data<source.parameters.template get<i>().params>();
        else
          output[i] = describe_parameter_data<source.sets.template get<i>().params.params>();
      }
      return output;
    }();
    if (index >= 0 && index < cases.size()) result = cases[index].describe(cases[index].values);
  }
  if constexpr (Test.parameterization_type == parameterization_types::Template ||
                Test.parameterization_type == parameterization_types::Dual) {
    static constexpr auto groups = std::define_static_array(
        std::meta::template_arguments_of(std::meta::type_of(Test.parameterize_annotation)));
    static constexpr auto indices = expansion_indices<groups.size()>();
    template for (constexpr auto i : indices) {
      if (index == i) {
        constexpr auto group = Test.parameterization_type == parameterization_types::Dual
                                   ? std::meta::template_arguments_of(groups[i])[0]
                                   : groups[i];
        if (!result.empty()) result += "; ";
        result += "types: ";
        bool first = true;
        template for (constexpr auto type :
                      std::define_static_array(std::meta::template_arguments_of(group))) {
          if (!std::exchange(first, false)) result += ", ";
          result += std::meta::display_string_of(type);
        }
      }
    }
  }
  return result;
}
