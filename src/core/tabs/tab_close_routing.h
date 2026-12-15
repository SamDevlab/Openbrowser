#pragma once

namespace openbrowser::core {

// A browser embedded in a shared window must never route an individual
// browser close to that window. Window shutdown explicitly opts into it.
enum class BrowserCloseRoute { RemoveTabView, ContinueWindowClose };

[[nodiscard]] constexpr BrowserCloseRoute RouteBrowserClose(const bool window_closing) noexcept {
    return window_closing ? BrowserCloseRoute::ContinueWindowClose : BrowserCloseRoute::RemoveTabView;
}

}  // namespace openbrowser::core
