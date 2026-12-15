#include "core/session/restore_scheduler.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace openbrowser::core {
RestoreScheduler::RestoreScheduler(const SessionSnapshot& snapshot, std::size_t max_in_flight,
                                   std::size_t max_records)
    : active_(snapshot.active_tab_id), limit_(max_in_flight) {
    if (!limit_ || snapshot.tabs.size() > max_records)
        throw std::invalid_argument("Invalid restore limits");
    std::unordered_set<TabId> ids;
    for (const auto& tab : snapshot.tabs) {
        if (tab.id.empty() || tab.url.empty() || !ids.insert(tab.id).second)
            throw std::invalid_argument("Invalid restore record");
        pending_.push_back(tab);
    }
    if (active_) {
        const auto it = std::find_if(pending_.begin(), pending_.end(),
            [&](const auto& tab) { return tab.id == *active_; });
        if (it != pending_.end()) std::rotate(pending_.begin(), it, it + 1);
        else active_.reset();
    }
}

std::size_t RestoreScheduler::DispatchReady(BrowserSession& session) {
    std::size_t dispatched = 0;
    while (!stopped_ && !pending_.empty() && in_flight_.size() < limit_) {
        auto record = std::move(pending_.front());
        pending_.pop_front();
        if (session.FindTab(record.id)) {
            if (active_ && *active_ == record.id) static_cast<void>(session.ActivateTab(record.id));
            ++completed_;
            continue;
        }
        Tab tab;
        tab.id = record.id;
        tab.url = record.url;
        tab.title = record.title.empty() ? record.url : record.title;
        tab.workspace_id = record.workspace_id;
        const bool active = active_ && *active_ == record.id;
        tab.lifecycle = active ? TabLifecycle::Active : TabLifecycle::Background;
        in_flight_.insert(record.id);
        if (session.OpenTab(std::move(tab), active)) ++dispatched;
        else { in_flight_.erase(record.id); ++failed_; }
    }
    return dispatched;
}

bool RestoreScheduler::Complete(const TabId& id, bool success) {
    if (!in_flight_.erase(id)) return false;
    if (success) ++completed_; else ++failed_;
    return true;
}

std::vector<TabId> RestoreScheduler::Cancel() {
    stopped_ = true;
    cancelled_ += pending_.size() + in_flight_.size();
    pending_.clear();
    std::vector<TabId> ids(in_flight_.begin(), in_flight_.end());
    std::sort(ids.begin(), ids.end());
    in_flight_.clear();
    return ids;
}

RestoreMetrics RestoreScheduler::Metrics() const noexcept {
    return {pending_.size(), in_flight_.size(), completed_, failed_, cancelled_};
}
}  // namespace openbrowser::core
