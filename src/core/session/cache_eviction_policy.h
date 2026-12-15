#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace openbrowser::core {

// A snapshot of a cache entry. Sequence numbers increase when entries are used.
struct CacheEntrySnapshot {
    std::string key;
    std::uint64_t bytes{0};
    std::uint64_t last_used_sequence{0};
    bool pinned{false};
};

struct CacheEvictionPlan {
    std::vector<std::string> keys;
    std::uint64_t remaining_bytes{0};
    bool within_budget{false};
};

// Plans eviction without changing the cache. Invalid keys or a byte total that
// cannot be represented by uint64_t produce no plan. Pinned entries are retained.
[[nodiscard]] std::optional<CacheEvictionPlan> PlanCacheEviction(
    std::span<const CacheEntrySnapshot> entries, std::uint64_t budget_bytes);

}  // namespace openbrowser::core
