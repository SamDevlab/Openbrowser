#pragma once

#include "core/localization/localization.h"

namespace openbrowser::desktop {

// Reads the platform's UI language preferences and maps them to a supported catalog.
[[nodiscard]] core::localization::Locale SystemUiLocale();

}  // namespace openbrowser::desktop
