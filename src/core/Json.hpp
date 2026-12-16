#pragma once

// Small helpers around nlohmann::json used by the chart parser. Keeping the
// coercion helpers in one place makes the parser tolerant of the many minor
// spelling differences between community chart exporters.

#include <nlohmann/json.hpp>

#include <initializer_list>
#include <string>
#include <string_view>

namespace rb::jsonutil {

using Json = nlohmann::json;

inline const Json* find(const Json& object, std::initializer_list<const char*> keys) {
    if (!object.is_object()) return nullptr;
    for (const char* key : keys) {
        auto it = object.find(key);
        if (it != object.end() && !it->is_null()) return &*it;
    }
    return nullptr;
}

inline double number(const Json& object, std::initializer_list<const char*> keys, double fallback) {
    const Json* value = find(object, keys);
    if (!value) return fallback;
    if (value->is_number()) return value->get<double>();
    if (value->is_boolean()) return value->get<bool>() ? 1.0 : 0.0;
    if (value->is_string()) {
        try {
            return std::stod(value->get<std::string>());
        } catch (...) {
            return fallback;
        }
    }
    return fallback;
}

inline double numberOr(const Json& object, std::initializer_list<const char*> keys, double fallback, double bad) {
    const double value = number(object, keys, bad);
    return value == bad ? fallback : value;
}

inline bool boolean(const Json& object, std::initializer_list<const char*> keys, bool fallback) {
    const Json* value = find(object, keys);
    if (!value) return fallback;
    if (value->is_boolean()) return value->get<bool>();
    if (value->is_number()) return value->get<double>() != 0.0;
    if (value->is_string()) {
        const std::string text = value->get<std::string>();
        return text == "1" || text == "true" || text == "True" || text == "yes";
    }
    return fallback;
}

inline std::string string(const Json& object, std::initializer_list<const char*> keys, const std::string& fallback = {}) {
    const Json* value = find(object, keys);
    if (!value) return fallback;
    if (value->is_string()) return value->get<std::string>();
    if (value->is_number_integer()) return std::to_string(value->get<long long>());
    if (value->is_number_float()) return std::to_string(value->get<double>());
    return fallback;
}

inline const Json* array(const Json& object, std::initializer_list<const char*> keys) {
    const Json* value = find(object, keys);
    return value && value->is_array() ? value : nullptr;
}

} // namespace rb::jsonutil
