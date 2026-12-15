#include "../apps/desktop/tab_close_lifecycle.h"

#include <iostream>
#include <stdexcept>

namespace {
using namespace openbrowser::desktop;

void Require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

void CloseOneOfThreeTabs() {
    TabCloseLifecycle first;
    TabCloseLifecycle second;
    TabCloseLifecycle third;
    Require(first.Request(true) == TabCloseRequest::CloseBrowser, "close browser while its view is attached");
    Require(!first.DetachScheduled(), "no detachment before CEF is ready");
    Require(first.Request(true) == TabCloseRequest::Ignore, "duplicate close ignored");
    Require(first.BrowserReady(false) == BrowserCloseDecision::DetachTabView, "detach only the closing tab");
    Require(first.DetachScheduled(), "preserve the view if OnBeforeClose precedes the posted task");
    Require(first.BrowserReady(false) == BrowserCloseDecision::Suppress, "duplicate callback cannot detach twice");
    Require(!second.Requested() && !third.Requested(), "other tabs remain open");
}

void WindowAndUncreatedTabs() {
    TabCloseLifecycle pending;
    Require(pending.Request(false) == TabCloseRequest::DetachView, "uncreated view can be detached immediately");
    TabCloseLifecycle closing;
    Require(closing.Request(true) == TabCloseRequest::CloseBrowser, "browser close requested");
    Require(closing.BrowserReady(true) == BrowserCloseDecision::AllowWindowClose, "explicit window shutdown proceeds");
    TabCloseLifecycle unrelated;
    Require(unrelated.BrowserReady(false) == BrowserCloseDecision::Suppress, "a tab cannot close the shared window");
}
}  // namespace

int main() {
    try {
        CloseOneOfThreeTabs();
        WindowAndUncreatedTabs();
        std::cout << "Tab close lifecycle tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
