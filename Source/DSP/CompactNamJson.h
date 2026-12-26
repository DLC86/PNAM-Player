#pragma once

#include <cmath>
#include <limits>
#include <string>
#include <system_error>
#if !defined(__APPLE__)
#include <charconv>
#endif

#include "DSP/ControlValueText.h"

namespace namparametric::dsp {
namespace compact_detail {

// Preserve the float32 value on reload while avoiding the extra digits
// introduced when a float is stored as a JSON double.
inline std::string FloatText(float value) {
  if (value == 0.0f) return std::signbit(value) ? "-0.0" : "0.0";
  std::string text;
#if !defined(__APPLE__)
  char buffer[64];
  const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
  if (result.ec == std::errc{}) text.assign(buffer, result.ptr);
#endif
  // Floating-point to_chars is unavailable on older supported macOS versions.
  if (text.empty()) text = FormatControlValue(value);
  if (text.find_first_of(".eE") == std::string::npos) text += ".0";
  return text;
}

template <typename Json>
void Append(std::string& out, const Json& value) {
  if (value.is_array()) {
    out += '[';
    bool first = true;
    for (const auto& item : value) {
      if (!first) out += ',';
      first = false;
      Append(out, item);
    }
    out += ']';
    return;
  }
  if (!value.is_object()) {
    out += value.dump();
    return;
  }
  const bool model = value.contains("architecture") && value.contains("config") &&
                     value.contains("weights");
  out += '{';
  bool first = true;
  for (auto it = value.begin(); it != value.end(); ++it) {
    if (!first) out += ',';
    first = false;
    const auto& key = it.key();
    out += Json(key).dump();
    out += ':';
    const auto& item = it.value();
    if (model && key == "weights" && item.is_array()) {
      out += '[';
      bool firstWeight = true;
      for (const auto& weight : item) {
        if (!firstWeight) out += ',';
        firstWeight = false;
        if (weight.is_number_float()) {
          const double wide = weight.template get<double>();
          if (std::isfinite(wide) && std::abs(wide) <= std::numeric_limits<float>::max()) {
            const float narrow = static_cast<float>(wide);
            if (static_cast<double>(narrow) == wide) {
              out += FloatText(narrow);
              continue;
            }
          }
        }
        // Values carrying more than float32 precision remain unchanged.
        out += weight.dump();
      }
      out += ']';
    } else if (key == "metadata") {
      out += item.dump();
    } else {
      Append(out, item);
    }
  }
  out += '}';
}

}  // namespace compact_detail

template <typename Json>
std::string CompactNamJson(const Json& model) {
  std::string text;
  compact_detail::Append(text, model);
  return text;
}

}  // namespace namparametric::dsp
