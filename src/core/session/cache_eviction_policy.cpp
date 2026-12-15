#include "core/session/cache_eviction_policy.h"

#include <algorithm>
#include <limits>
#include <set>
#include <string_view>

namespace openbrowser::core {

std::optional<CacheEvictionPlan> PlanCacheEviction(
    const std::span<const CacheEntrySnapshot> entries, const std::uint64_t budget_bytes) {
    std::uint64_t total = 0;
    std::set<std::string_view> keys;
    std::vector<const CacheEntrySnapshot*> candidates;
    for (const auto& entry : entries) {
        if (entry.key.empty() || !keys.insert(entry.key).second ||
            entry.bytes > std::numeric_limits<std::uint64_t>::max() - total) {
            return std::nullopt;
        }
        total += entry.bytes;
        if (!entry.pinned && entry.bytes != 0) {
            candidates.push_back(&entry);
        }
    }

    std::sort(candidates.begin(), candidates.end(), [](const auto* a, const auto* b) {
        if (a->last_used_sequence != b->last_used_sequence) {
            return a->last_used_sequence < b->last_used_sequence;
        }
        return a->key < b->key;
    });

    CacheEvictionPlan plan;
    plan.remaining_bytes = total;
    for (const auto* entry : candidates) {
        if (plan.remaining_bytes <= budget_bytes) {
            break;
        }
        plan.keys.push_back(entry->key);
        plan.remaining_bytes -= entry->bytes;
    }
    plan.within_budget = plan.remaining_bytes <= budget_bytes;
    return plan;
}

}  // namespace openbrowser::core
