#include "core/localization/format.h"

#include <array>
#include <string_view>

namespace openbrowser::core::localization {
namespace {

std::string Padded(const unsigned value, const std::size_t width) {
    auto text = std::to_string(value);
    if (text.size() < width) text.insert(0, width - text.size(), '0');
    return text;
}

bool LeapYear(const int year) {
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

}  // namespace

std::string FormatNumber(const Locale locale, const std::uint64_t value) {
    const auto digits = std::to_string(value);
    std::string result;
    result.reserve(digits.size() + digits.size() / 3);
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i != 0 && (digits.size() - i) % 3 == 0) {
            result += locale == Locale::PtBr ? '.' : ',';
        }
        result += digits[i];
    }
    return result;
}

std::string FormatByteSize(const Locale locale, const std::uint64_t bytes) {
    constexpr std::array<std::string_view, 7> units{"B", "KiB", "MiB", "GiB", "TiB", "PiB", "EiB"};
    std::uint64_t unit = 1;
    std::size_t index = 0;
    while (index + 1 < units.size() && bytes / unit >= 1024) {
        unit *= 1024;
        ++index;
    }
    auto result = FormatNumber(locale, bytes / unit);
    // The largest unit is 2^60, so multiplying its remainder by ten fits.
    const auto tenth = ((bytes % unit) * 10) / unit;
    if (tenth != 0) {
        result += locale == Locale::PtBr ? ',' : '.';
        result += std::to_string(tenth);
    }
    result += ' ';
    result += units[index];
    return result;
}

std::optional<std::string> FormatDate(const Locale locale, const int year,
                                      const unsigned month, const unsigned day) {
    constexpr std::array<unsigned, 12> days{31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (year < 1 || year > 9999 || month < 1 || month > 12 || day < 1) return std::nullopt;
    const auto maximum = days[month - 1] + (month == 2 && LeapYear(year) ? 1U : 0U);
    if (day > maximum) return std::nullopt;
    const auto y = Padded(static_cast<unsigned>(year), 4);
    const auto m = Padded(month, 2);
    const auto d = Padded(day, 2);
    return locale == Locale::PtBr ? d + "/" + m + "/" + y : m + "/" + d + "/" + y;
}

}  // namespace openbrowser::core::localization
