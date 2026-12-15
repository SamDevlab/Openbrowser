#include "core/session/cache_eviction_policy.h"

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

namespace {

int failures = 0;

void Require(const bool condition, const std::string& message) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

void TestOrderAndBudget() {
    using namespace openbrowser::core;
    std::vector<CacheEntrySnapshot> entries{
        {"b", 20, 1, false}, {"a", 10, 1, false}, {"recent", 30, 8, false},
        {"pinned", 40, 0, true}, {"empty", 0, 0, false}};
    const std::vector<std::string> expected{"a", "b"};
    for (int i = 0; i < 2; ++i) {
        const auto plan = PlanCacheEviction(entries, 70);
        Require(plan.has_value(), "valid snapshot produces a plan");
        if (plan) {
            Require(plan->keys == expected, "oldest entries first with key tie break");
            Require(plan->remaining_bytes == 70 && plan->within_budget, "budget reached exactly");
        }
        std::reverse(entries.begin(), entries.end());
    }
    const auto no_eviction = PlanCacheEviction(entries, 100);
    Require(no_eviction && no_eviction->keys.empty() && no_eviction->within_budget,
            "no eviction when already within budget");
    const auto pinned = PlanCacheEviction(entries, 0);
    Require(pinned && pinned->remaining_bytes == 40 && !pinned->within_budget && pinned->keys.size() == 3,
            "pinned bytes remain when budget cannot be reached");
    const auto empty = PlanCacheEviction({}, 0);
    Require(empty && empty->within_budget && empty->keys.empty(), "empty cache");
}

void TestInvalidSnapshots() {
    using namespace openbrowser::core;
    const std::vector<CacheEntrySnapshot> duplicate{{"same", 1, 0, false}, {"same", 2, 1, true}};
    const std::vector<CacheEntrySnapshot> empty_key{{"", 1, 0, false}};
    const std::vector<CacheEntrySnapshot> overflow{
        {"large", std::numeric_limits<std::uint64_t>::max(), 0, false}, {"extra", 1, 1, false}};
    Require(!PlanCacheEviction(duplicate, 0), "duplicate keys rejected");
    Require(!PlanCacheEviction(empty_key, 0), "empty key rejected");
    Require(!PlanCacheEviction(overflow, 0), "byte count overflow rejected");
}

}  // namespace

int main() {
    TestOrderAndBudget();
    TestInvalidSnapshots();
    if (failures != 0) return 1;
    std::cout << "Openbrowser cache eviction invariants: PASS\n";
    return 0;
}
