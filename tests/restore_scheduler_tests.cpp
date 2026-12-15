#include "core/session/restore_scheduler.h"
#include "fakes/fake_browser_engine.h"

#include <iostream>
#include <stdexcept>

namespace {
void Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
}
int main() {
    using namespace openbrowser::core;
    try {
        openbrowser::tests::FakeBrowserEngine engine;
        BrowserSession session(engine);
        SessionSnapshot snapshot;
        snapshot.active_tab_id = "b";
        snapshot.tabs = {{"a", "https://a.test", "", {}, TabLifecycle::Background},
                         {"b", "https://b.test", "", {}, TabLifecycle::Active},
                         {"c", "https://c.test", "", {}, TabLifecycle::Background}};
        RestoreScheduler scheduler(snapshot, 2);
        Require(scheduler.DispatchReady(session) == 2, "initial dispatch");
        Require(session.ActiveTabId() == "b" && !session.FindTab("c"), "priority and cap");
        Require(scheduler.DispatchReady(session) == 0, "in-flight cap");
        Require(scheduler.Complete("b", true) && !scheduler.Complete("b", true), "completion");
        Require(scheduler.DispatchReady(session) == 1 && session.FindTab("c"), "next dispatch");
        const auto cancelled = scheduler.Cancel();
        Require(cancelled.size() == 2 && cancelled[0] == "a" && cancelled[1] == "c", "cancel order");
        Require(scheduler.Metrics().cancelled == 2 && scheduler.DispatchReady(session) == 0, "stopped");
        snapshot.tabs.push_back(snapshot.tabs.front());
        bool rejected = false;
        try { RestoreScheduler invalid(snapshot, 1); } catch (const std::invalid_argument&) { rejected = true; }
        Require(rejected, "duplicate rejected");
        std::cout << "Restore scheduler tests passed\n";
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
