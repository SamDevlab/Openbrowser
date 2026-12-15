#include "core/history/history_manager.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <new>
#include <string>
#include <vector>

// Track ordinary allocations made by the two queries in this process.
// Over-aligned allocations and allocator bookkeeping are outside the count.
namespace {
struct alignas(std::max_align_t) Header { std::size_t bytes; bool tracked; };
thread_local bool tracking = false;
thread_local std::size_t current = 0;
thread_local std::size_t peak = 0;
}
void* operator new(std::size_t size) {
    if (size > std::numeric_limits<std::size_t>::max() - sizeof(Header)) throw std::bad_alloc();
    auto* h = static_cast<Header*>(std::malloc(sizeof(Header) + size));
    if (!h) throw std::bad_alloc();
    h->bytes = size;
    h->tracked = tracking;
    if (tracking) { current += size; peak = std::max(peak, current); }
    return h + 1;
}
void operator delete(void* p) noexcept {
    if (!p) return;
    auto* h = static_cast<Header*>(p) - 1;
    if (h->tracked) current -= h->bytes;
    std::free(h);
}
void operator delete(void* p, std::size_t) noexcept { ::operator delete(p); }
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete[](void* p) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::size_t) noexcept { ::operator delete(p); }

int main() {
    using namespace openbrowser::core;
    HistoryManager history;
    for (int i = 0; i < 5000; ++i) {
        const auto id = std::to_string(i);
        history.RecordVisit("https://example.com/" + std::string(100, 'x') + id,
                            "A long history title for local benchmark " + id);
    }
    constexpr std::size_t limit = 20;
    // Reproduce the former full-copy implementation for the same query.
    const auto snapshot = history.ListHistory(5000);
    tracking = true;
    {
        auto copy = snapshot;
        std::sort(copy.begin(), copy.end(), [](const auto& a, const auto& b) {
            return a.last_visit_time_ms > b.last_visit_time_ms;
        });
        copy.resize(limit);
    }
    tracking = false;
    const auto old_peak = peak;
    peak = 0;
    tracking = true;
    {
        const auto result = history.ListHistory(limit);
        if (result.size() != limit) return 1;
    }
    tracking = false;
    std::cout << "{\"entries\":5000,\"limit\":20,\"full_copy_peak_bytes\":" << old_peak
              << ",\"bounded_query_peak_bytes\":" << peak << "}\n";
}
