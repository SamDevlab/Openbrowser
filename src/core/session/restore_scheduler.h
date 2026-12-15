#pragma once

#include "core/session/session_persistence.h"

#include <cstddef>
#include <deque>
#include <optional>
#include <unordered_set>
#include <vector>

namespace openbrowser::core {

struct RestoreMetrics {
    std::size_t pending{0};
    std::size_t in_flight{0};
    std::size_t completed{0};
    std::size_t failed{0};
    std::size_t cancelled{0};
};

// Thread-confined coordinator. The owner calls Complete when navigation
// settles and DispatchReady again when capacity becomes available.
class RestoreScheduler {
public:
    RestoreScheduler(const SessionSnapshot& snapshot, std::size_t max_in_flight,
                     std::size_t max_records = 4096);
    std::size_t DispatchReady(BrowserSession& session);
    bool Complete(const TabId& id, bool success);
    // Returns dispatched IDs whose navigation the owner should cancel.
    [[nodiscard]] std::vector<TabId> Cancel();
    [[nodiscard]] RestoreMetrics Metrics() const noexcept;

private:
    std::deque<SessionTabRecord> pending_;
    std::unordered_set<TabId> in_flight_;
    std::optional<TabId> active_;
    std::size_t limit_;
    std::size_t completed_{0}, failed_{0}, cancelled_{0};
    bool stopped_{false};
};

}  // namespace openbrowser::core
