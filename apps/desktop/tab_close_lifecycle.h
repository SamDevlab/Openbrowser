#pragma once

namespace openbrowser::desktop {

// CEF may finish a browser close synchronously or on a later UI turn.
// Keep the shared window open while a tab's BrowserView is being retired.
enum class TabCloseRequest { Ignore, CloseBrowser, DetachView };
enum class BrowserCloseDecision { AllowWindowClose, Suppress, DetachTabView };

class TabCloseLifecycle {
public:
    [[nodiscard]] TabCloseRequest Request(bool has_browser) noexcept {
        if (requested_) return TabCloseRequest::Ignore;
        requested_ = true;
        return has_browser ? TabCloseRequest::CloseBrowser : TabCloseRequest::DetachView;
    }

    [[nodiscard]] BrowserCloseDecision BrowserReady(bool window_close_requested) noexcept {
        if (window_close_requested) return BrowserCloseDecision::AllowWindowClose;
        if (!requested_ || detach_scheduled_) return BrowserCloseDecision::Suppress;
        detach_scheduled_ = true;
        return BrowserCloseDecision::DetachTabView;
    }

    [[nodiscard]] bool Requested() const noexcept { return requested_; }
    [[nodiscard]] bool DetachScheduled() const noexcept { return detach_scheduled_; }

private:
    bool requested_{false};
    bool detach_scheduled_{false};
};

}  // namespace openbrowser::desktop
