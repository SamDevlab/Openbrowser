#include "core/capabilities/capability_policy.h"
#include "core/focus_queue/focus_queue.h"
#include "core/session/browser_session.h"
#include "core/tabs/tab_close_routing.h"
#include "fakes/fake_browser_engine.h"

#include <iostream>
#include <optional>
#include <string>
#include <utility>

namespace {

int failures = 0;

void Require(const bool condition, const std::string& message) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

openbrowser::core::Tab MakeTab(std::string id, std::string url, std::string title) {
    return openbrowser::core::Tab{
        .id = std::move(id),
        .url = std::move(url),
        .title = std::move(title),
        .lifecycle = openbrowser::core::TabLifecycle::Background,
        .workspace_id = std::nullopt,
    };
}

void TestFocusQueueIdentityAndOrdering() {
    openbrowser::core::FocusQueue queue;

    Require(queue.Enqueue({.id = "docs", .url = "https://example.test/docs", .tab_id = std::nullopt, .workspace_id = std::nullopt, .state = openbrowser::core::FocusState::Next}), "enqueue docs");
    Require(queue.Enqueue({.id = "issue", .url = "https://example.test/issue", .tab_id = std::nullopt, .workspace_id = std::nullopt, .state = openbrowser::core::FocusState::Next}), "enqueue issue");
    Require(!queue.Enqueue({.id = "docs", .url = "https://example.test/duplicate", .tab_id = std::nullopt, .workspace_id = std::nullopt, .state = openbrowser::core::FocusState::Next}), "reject duplicate queue id");
    Require(queue.Move("issue", 0), "move issue to front");
    Require(queue.Items().front().id == "issue", "queue order follows explicit priority");
}

void TestFocusQueueAllowsUrlWithoutLiveTab() {
    openbrowser::core::FocusQueue queue;
    Require(
        queue.Enqueue({.id = "later", .url = "https://example.test/later", .tab_id = std::nullopt, .workspace_id = std::nullopt, .state = openbrowser::core::FocusState::Later}),
        "enqueue URL-only focus item");

    const auto* item = queue.Find("later");
    Require(item != nullptr, "find URL-only item");
    Require(item != nullptr && !item->tab_id.has_value(), "focus item does not require a live tab");
}

void TestOnlyOnePromotedNowItem() {
    openbrowser::core::FocusQueue queue;
    Require(queue.Enqueue({.id = "a", .url = "https://a.test", .tab_id = std::nullopt, .workspace_id = std::nullopt, .state = openbrowser::core::FocusState::Next}), "enqueue a");
    Require(queue.Enqueue({.id = "b", .url = "https://b.test", .tab_id = std::nullopt, .workspace_id = std::nullopt, .state = openbrowser::core::FocusState::Next}), "enqueue b");
    Require(queue.PromoteToNow("a"), "promote a");
    Require(queue.PromoteToNow("b"), "promote b");

    const auto* a = queue.Find("a");
    const auto* b = queue.Find("b");
    Require(a != nullptr && a->state == openbrowser::core::FocusState::Next, "previous now item is demoted");
    Require(b != nullptr && b->state == openbrowser::core::FocusState::Now, "selected item becomes now");
    Require(queue.Items().front().id == "b", "now item moves to front");
}

void TestCapabilitiesDenyByDefault() {
    openbrowser::core::CapabilityPolicy policy;
    const openbrowser::core::CapabilityContext context{};

    Require(
        policy.Resolve(openbrowser::core::Capability::Sync, context) == openbrowser::core::CapabilityDecision::Deny,
        "undeclared capability is denied");
    Require(
        policy.Resolve(openbrowser::core::Capability::CrashReport, context) == openbrowser::core::CapabilityDecision::Deny,
        "undeclared browser egress is denied");
}

void TestCapabilityPrecedence() {
    using openbrowser::core::Capability;
    using openbrowser::core::CapabilityContext;
    using openbrowser::core::CapabilityDecision;
    using openbrowser::core::CapabilityPolicy;

    CapabilityPolicy policy;
    policy.SetGlobal(Capability::PageNetwork, CapabilityDecision::Allow);
    policy.SetWorkspace("work", Capability::PageNetwork, CapabilityDecision::Ask);
    policy.SetOrigin("https://private.test", Capability::PageNetwork, CapabilityDecision::Deny);
    policy.SetSession("temporary-override", Capability::PageNetwork, CapabilityDecision::Allow);

    Require(
        policy.Resolve(Capability::PageNetwork, CapabilityContext{}) == CapabilityDecision::Allow,
        "global policy applies without narrower scope");
    Require(
        policy.Resolve(Capability::PageNetwork, CapabilityContext{.workspace_id = "work", .origin = std::nullopt, .session_id = std::nullopt}) == CapabilityDecision::Ask,
        "workspace overrides global");
    Require(
        policy.Resolve(
            Capability::PageNetwork,
            CapabilityContext{.workspace_id = "work", .origin = "https://private.test", .session_id = std::nullopt}) == CapabilityDecision::Deny,
        "origin overrides workspace");
    Require(
        policy.Resolve(
            Capability::PageNetwork,
            CapabilityContext{
                .workspace_id = "work",
                .origin = "https://private.test",
                .session_id = "temporary-override"}) == CapabilityDecision::Allow,
        "session override has highest precedence");
}

void TestBrowserSessionActivationInvariant() {
    openbrowser::tests::FakeBrowserEngine engine;
    openbrowser::core::BrowserSession session(engine);

    Require(session.OpenTab(MakeTab("a", "https://a.test", "A")), "open first tab");
    Require(session.ActiveTabId() == std::optional<openbrowser::core::TabId>{"a"}, "first tab is active");
    Require(session.OpenTab(MakeTab("b", "https://b.test", "B")), "open second tab");
    Require(session.ActiveTabId() == std::optional<openbrowser::core::TabId>{"b"}, "new active tab replaces previous active tab");

    const auto* a = session.FindTab("a");
    const auto* b = session.FindTab("b");
    Require(a != nullptr && a->lifecycle == openbrowser::core::TabLifecycle::Background, "previous active tab becomes background");
    Require(b != nullptr && b->lifecycle == openbrowser::core::TabLifecycle::Active, "new tab is active");
}

void TestBrowserSessionBackgroundAndSuspension() {
    openbrowser::tests::FakeBrowserEngine engine;
    openbrowser::core::BrowserSession session(engine);

    Require(session.OpenTab(MakeTab("a", "https://a.test", "A")), "open active tab");
    Require(session.OpenTab(MakeTab("b", "https://b.test", "B"), false), "open background tab");
    Require(!session.SuspendTab("a"), "active tab cannot be suspended");
    Require(session.SuspendTab("b"), "background tab can be suspended");
    Require(session.FindTab("b")->lifecycle == openbrowser::core::TabLifecycle::Suspended, "background lifecycle becomes suspended");
    Require(session.ActivateTab("b"), "activating suspended tab resumes it");
    Require(session.FindTab("b")->lifecycle == openbrowser::core::TabLifecycle::Active, "resumed tab becomes active");
    Require(engine.Count(openbrowser::tests::EngineCommandType::Resume) == 1, "engine receives resume before activation");
}

void TestBrowserSessionNavigationAndCloseFallback() {
    openbrowser::tests::FakeBrowserEngine engine;
    openbrowser::core::BrowserSession session(engine);

    Require(session.OpenTab(MakeTab("a", "https://a.test", "A")), "open tab a");
    Require(session.OpenTab(MakeTab("b", "https://b.test", "B")), "open tab b");
    Require(session.OpenTab(MakeTab("c", "https://c.test", "C"), false), "open tab c in background");

    Require(session.Navigate("b", "https://b.test/docs"), "request navigation on active tab");
    Require(session.FindTab("b")->url == "https://b.test", "request does not overwrite confirmed/display URL before engine commit");
    Require(
        session.FindTab("b")->pending_url == std::optional<std::string>{"https://b.test/docs"},
        "session records pending navigation target");
    Require(
        session.FindTab("b")->navigation_state == openbrowser::core::NavigationState::Requested,
        "navigation enters requested state before engine confirmation");
    Require(engine.commands.back().type == openbrowser::tests::EngineCommandType::Navigate, "engine receives navigation command");

    Require(session.CloseTab("b"), "close active tab");
    Require(session.ActiveTabId().has_value(), "closing active tab selects fallback");
    Require(*session.ActiveTabId() == "c", "fallback prefers tab at closed index");
    Require(session.FindTab("c")->lifecycle == openbrowser::core::TabLifecycle::Active, "fallback tab becomes active");
}

void TestBrowserSessionClosingFirstTabKeepsRemainingTabsAlive() {
    openbrowser::tests::FakeBrowserEngine engine;
    openbrowser::core::BrowserSession session(engine);

    Require(session.OpenTab(MakeTab("first", "https://first.test", "First")), "open first tab");
    Require(session.OpenTab(MakeTab("second", "https://second.test", "Second"), false), "open second tab in background");
    Require(session.OpenTab(MakeTab("third", "https://third.test", "Third"), false), "open third tab in background");
    Require(session.ActiveTabId() == std::optional<openbrowser::core::TabId>{"first"}, "first tab remains active before close");

    Require(session.CloseTab("first"), "close first active tab");
    Require(session.Tabs().size() == 2, "closing first tab keeps the remaining tabs");
    Require(session.FindTab("first") == nullptr, "closed first tab leaves the model");
    Require(session.ActiveTabId() == std::optional<openbrowser::core::TabId>{"second"}, "next tab becomes active after closing first tab");
    Require(session.FindTab("second") != nullptr && session.FindTab("second")->lifecycle == openbrowser::core::TabLifecycle::Active, "fallback tab is active");

    Require(session.OpenTab(MakeTab("fourth", "https://fourth.test", "Fourth")), "open another active tab");
    Require(session.CloseTab("second"), "close a non-active earlier tab");
    Require(session.Tabs().size() == 2, "closing non-active tab keeps session alive");
    Require(session.ActiveTabId() == std::optional<openbrowser::core::TabId>{"fourth"}, "closing non-active tab preserves active tab");
}

void TestBrowserCloseRouting() {
    using openbrowser::core::BrowserCloseRoute;
    using openbrowser::core::RouteBrowserClose;
    Require(RouteBrowserClose(false) == BrowserCloseRoute::RemoveTabView,
        "individual browser close routes to its tab view");
    Require(RouteBrowserClose(true) == BrowserCloseRoute::ContinueWindowClose,
        "explicit window shutdown permits the window close route");

    openbrowser::tests::FakeBrowserEngine engine;
    openbrowser::core::BrowserSession session(engine);
    Require(session.OpenTab(MakeTab("first", "https://first.test", "First")), "open first tab");
    Require(session.OpenTab(MakeTab("second", "https://second.test", "Second"), false), "open second tab");
    Require(session.OpenTab(MakeTab("third", "https://third.test", "Third"), false), "open third tab");
    session.OnTabCloseRequested("first");
    Require(session.Tabs().size() == 2 && session.FindTab("first") == nullptr &&
        session.ActiveTabId() == std::optional<openbrowser::core::TabId>{"second"},
        "browser-requested close preserves other tabs and selects a fallback");
}

void TestBrowserSessionNormalizesNewTabLifecycle() {
    openbrowser::tests::FakeBrowserEngine engine;
    openbrowser::core::BrowserSession session(engine);

    Require(session.OpenTab(MakeTab("a", "https://a.test", "A")), "open active tab for lifecycle normalization");

    auto suspended = MakeTab("b", "https://b.test", "B");
    suspended.lifecycle = openbrowser::core::TabLifecycle::Suspended;
    Require(session.OpenTab(std::move(suspended), false), "open pre-labeled suspended tab in background");
    Require(
        session.FindTab("b") != nullptr &&
            session.FindTab("b")->lifecycle == openbrowser::core::TabLifecycle::Background,
        "new background tab normalizes suspended lifecycle");

    auto discarded = MakeTab("c", "https://c.test", "C");
    discarded.lifecycle = openbrowser::core::TabLifecycle::Discarded;
    Require(session.OpenTab(std::move(discarded), false), "open pre-labeled discarded tab in background");
    Require(
        session.FindTab("c") != nullptr &&
            session.FindTab("c")->lifecycle == openbrowser::core::TabLifecycle::Background,
        "new background tab normalizes discarded lifecycle");

    Require(
        engine.Count(openbrowser::tests::EngineCommandType::Suspend) == 0,
        "opening normalized tabs does not emit an implicit suspend command");
}

void TestEngineNavigationEventsAreAuthoritative() {
    openbrowser::tests::FakeBrowserEngine engine;
    openbrowser::core::BrowserSession session(engine);

    Require(session.OpenTab(MakeTab("a", "https://a.test", "A")), "open event test tab");
    Require(session.FindTab("a")->navigation_state == openbrowser::core::NavigationState::Requested, "new tab starts with requested navigation");
    Require(session.FindTab("a")->pending_url == std::optional<std::string>{"https://a.test"}, "initial target is pending");

    engine.EmitNavigationStarted("a", "https://a.test");
    Require(session.FindTab("a")->navigation_state == openbrowser::core::NavigationState::Loading, "engine start moves tab to loading");

    engine.EmitNavigationCommitted("a", "https://a.test/home");
    Require(session.FindTab("a")->url == "https://a.test/home", "engine commit updates confirmed URL");
    Require(!session.FindTab("a")->pending_url.has_value(), "commit clears pending URL");
    Require(session.FindTab("a")->navigation_state == openbrowser::core::NavigationState::Idle, "commit returns navigation to idle");

    Require(session.Navigate("a", "https://a.test/next"), "request second navigation");
    Require(session.FindTab("a")->url == "https://a.test/home", "second request preserves last committed URL");

    engine.EmitNavigationStarted("a", "https://redirect.test/step");
    Require(session.FindTab("a")->pending_url == std::optional<std::string>{"https://redirect.test/step"}, "engine redirect updates pending target");

    engine.EmitNavigationCommitted("a", "https://final.test/page");
    Require(session.FindTab("a")->url == "https://final.test/page", "final engine commit wins over requested URL");
}

void TestEngineFailureTitleAndCrashEvents() {
    openbrowser::tests::FakeBrowserEngine engine;
    openbrowser::core::BrowserSession session(engine);

    Require(session.OpenTab(MakeTab("a", "https://a.test", "Original")), "open failure event tab");
    engine.EmitNavigationCommitted("a", "https://a.test");

    Require(session.Navigate("a", "https://offline.test"), "request failing navigation");
    engine.EmitNavigationFailed("a", "https://offline.test", -105, "name not resolved");
    Require(session.FindTab("a")->url == "https://a.test", "failed navigation preserves last committed URL");
    Require(session.FindTab("a")->pending_url == std::optional<std::string>{"https://offline.test"}, "failed target remains inspectable");
    Require(session.FindTab("a")->navigation_state == openbrowser::core::NavigationState::Failed, "failure event marks navigation failed");
    Require(session.FindTab("a")->last_error == std::optional<std::string>{"name not resolved"}, "failure reason is normalized into tab state");

    engine.EmitTitleChanged("a", "Updated title");
    Require(session.FindTab("a")->title == "Updated title", "title changes are engine-confirmed");

    engine.EmitRendererCrashed("a", "renderer process terminated");
    Require(session.FindTab("a")->renderer_crashed, "renderer crash is visible in core state");
    Require(session.FindTab("a")->navigation_state == openbrowser::core::NavigationState::Failed, "renderer crash leaves tab in failed navigation state");
    Require(session.FindTab("a")->last_error == std::optional<std::string>{"renderer process terminated"}, "renderer crash reason is retained");
}

void TestEngineEventSinkLifetime() {
    openbrowser::tests::FakeBrowserEngine engine;
    Require(engine.event_sink == nullptr, "fake engine starts without event sink");

    {
        openbrowser::core::BrowserSession session(engine);
        Require(engine.event_sink != nullptr, "session registers itself as engine event sink");
    }

    Require(engine.event_sink == nullptr, "session destruction detaches engine event sink");
}

void TestBrowserSessionRejectsInvalidIdentity() {
    openbrowser::tests::FakeBrowserEngine engine;
    openbrowser::core::BrowserSession session(engine);

    Require(!session.OpenTab(MakeTab("", "https://a.test", "A")), "reject empty tab id");
    Require(!session.OpenTab(MakeTab("a", "", "A")), "reject empty URL");
    Require(session.OpenTab(MakeTab("a", "https://a.test", "A")), "open valid tab");
    Require(!session.OpenTab(MakeTab("a", "https://duplicate.test", "Duplicate")), "reject duplicate tab id");
}

}  // namespace

int main() {
    TestFocusQueueIdentityAndOrdering();
    TestFocusQueueAllowsUrlWithoutLiveTab();
    TestOnlyOnePromotedNowItem();
    TestCapabilitiesDenyByDefault();
    TestCapabilityPrecedence();
    TestBrowserSessionActivationInvariant();
    TestBrowserSessionBackgroundAndSuspension();
    TestBrowserSessionNavigationAndCloseFallback();
    TestBrowserSessionClosingFirstTabKeepsRemainingTabsAlive();
    TestBrowserCloseRouting();
    TestBrowserSessionNormalizesNewTabLifecycle();
    TestEngineNavigationEventsAreAuthoritative();
    TestEngineFailureTitleAndCrashEvents();
    TestEngineEventSinkLifetime();
    TestBrowserSessionRejectsInvalidIdentity();

    if (failures != 0) {
        std::cerr << failures << " test assertion(s) failed\n";
        return 1;
    }

    std::cout << "Openbrowser core invariants: PASS\n";
    return 0;
}
