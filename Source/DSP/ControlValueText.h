#pragma once

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <string>

namespace namparametric::dsp {

// Floating-point std::to_chars is unavailable before macOS 13.3.
// This is called only for suggested export filenames, never on the audio thread.
// Try the decimal precisions needed for float32 round trips, preferring the
// shortest round-tripping spelling and fixed notation on equal-length ties.
inline std::string FormatControlValue(float value) {
  if (value == 0.0f) return std::signbit(value) ? "-0" : "0";
  if (!std::isfinite(value)) {
    if (std::isnan(value)) return "nan";
    return std::signbit(value) ? "-inf" : "inf";
  }

  auto format = [value](std::ios_base::fmtflags style, int precision) {
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream.setf(style, std::ios_base::floatfield);
    stream << std::setprecision(precision) << value;
    return stream.str();
  };
  auto roundTrips = [value](const std::string& text) {
    std::istringstream stream(text);
    stream.imbue(std::locale::classic());
    double parsed = 0.0;
    // Parse in double to avoid float stream extraction rejecting subnormals.
    return (stream >> parsed) && stream.eof() && static_cast<float>(parsed) == value;
  };

  std::string best;
  for (int digits = 1; digits <= std::numeric_limits<float>::max_digits10; ++digits) {
    const auto scientific = format(std::ios_base::scientific, digits - 1);
    const int exponent = std::stoi(scientific.substr(scientific.find('e') + 1));
    const auto fixed = format(std::ios_base::fixed, std::max(0, digits - 1 - exponent));
    const auto consider = [&](const std::string& candidate, bool preferFixed) {
      if ((best.empty() || candidate.size() < best.size() ||
           (preferFixed && candidate.size() == best.size() &&
            best.find('e') != std::string::npos)) &&
          roundTrips(candidate))
        best = candidate;
    };
    consider(fixed, true);
    consider(scientific, false);
  }
  return best.empty() ? format(std::ios_base::fmtflags(0), std::numeric_limits<float>::max_digits10)
                      : best;
}

}  // namespace namparametric::dsp
