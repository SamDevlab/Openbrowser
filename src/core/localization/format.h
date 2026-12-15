#pragma once

#include "core/localization/localization.h"

#include <cstdint>
#include <optional>
#include <string>

namespace openbrowser::core::localization {

// Formats numeric values without consulting the process locale.
[[nodiscard]] std::string FormatNumber(Locale locale, std::uint64_t value);
[[nodiscard]] std::string FormatByteSize(Locale locale, std::uint64_t bytes);

// Formats a Gregorian calendar date, or returns no value for an invalid date.
[[nodiscard]] std::optional<std::string> FormatDate(Locale locale, int year, unsigned month, unsigned day);

}  // namespace openbrowser::core::localization
