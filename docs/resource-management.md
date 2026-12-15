# Resource management policies

The core provides deterministic decisions over a snapshot of browser resources. The caller owns measurement, applies the decisions, and handles failures. The policies do not read system memory or measure performance themselves.

## Tab discard

`TabDiscardPolicy` counts live background tabs and selects candidates for the configured limit. Moderate pressure halves that limit. Critical pressure selects every eligible background tab. The active tab is always protected. Playing audio and Focus Now tabs are protected when their configuration flags are enabled.

When Focus Next priority is enabled, ordinary tabs are selected before Focus Next tabs. Within each group the least recently activated tab comes first, with session order breaking ties. Focus Next remains eligible under critical pressure. The policy can only reduce the count as far as the protected tabs allow.

## Cache eviction

`PlanCacheEviction` accepts a snapshot with unique nonempty keys, byte sizes, use sequences, and pin flags. It returns keys in least recently used order until the byte budget is met. Equal sequences are ordered by key. Pinned and zero byte entries are never selected.

An invalid key, duplicate key, or overflowing byte total returns no plan. A valid plan can report `within_budget == false` when pinned entries alone exceed the budget. Callers must account for changes to the cache between planning and applying the plan. The core planner does not own or mutate a cache.

Both policies operate on the supplied finite snapshot. Cache planning uses space proportional to the number of entries and sorts candidates in O(n log n) time. The test targets `openbrowser.tab_discard` and `openbrowser.cache_eviction` cover ordering, limits, protected entries, and invalid snapshots.

## Measurement

Use the performance harness when available to compare actual memory and CPU behavior. A changed candidate order alone does not establish a memory or latency improvement.
