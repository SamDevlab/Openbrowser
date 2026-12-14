#pragma once

namespace openbrowser::desktop {

// These events describe browser callbacks, not a pixel presentation fence.
enum class PerformanceEvent {
    StartupComplete,
    TabCreated,
    SessionRestored,
};

// Does nothing unless launched by the performance harness.
void RecordPerformanceEvent(PerformanceEvent event) noexcept;

}  // namespace openbrowser::desktop
