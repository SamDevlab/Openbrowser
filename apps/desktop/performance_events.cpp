#include "performance_events.h"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__linux__)
#include <time.h>
#include <unistd.h>
#endif

namespace openbrowser::desktop {
namespace {

struct EventConfig {
    std::filesystem::path directory;
    std::string clock;
};

EventConfig ReadConfig() {
#if defined(_WIN32)
    const DWORD size = GetEnvironmentVariableW(L"OPENBROWSER_PERF_RUN_DIR", nullptr, 0);
    if (size == 0) return {};
    std::vector<wchar_t> buffer(size);
    const DWORD length = GetEnvironmentVariableW(L"OPENBROWSER_PERF_RUN_DIR", buffer.data(), size);
    if (length == 0 || length >= size) return {};
    wchar_t clock_buffer[32]{};
    const DWORD clock_length = GetEnvironmentVariableW(
        L"OPENBROWSER_PERF_CLOCK", clock_buffer, static_cast<DWORD>(std::size(clock_buffer)));
    const std::wstring_view clock = clock_length < std::size(clock_buffer)
        ? std::wstring_view(clock_buffer, clock_length) : std::wstring_view{};
    const char* clock_name = clock == L"windows_tick" ? "windows_tick" :
                             clock == L"windows_qpc" ? "windows_qpc" : "";
    return {std::filesystem::path(buffer.data()), clock_name};
#elif defined(__linux__)
    const char* directory = std::getenv("OPENBROWSER_PERF_RUN_DIR");
    const char* clock = std::getenv("OPENBROWSER_PERF_CLOCK");
    return {directory ? std::filesystem::path(directory) : std::filesystem::path{}, clock ? clock : ""};
#else
    return {};
#endif
}

std::uint64_t MonotonicNanoseconds(const std::string& clock) noexcept {
#if defined(_WIN32)
    if (clock == "windows_tick") return GetTickCount64() * 1'000'000ULL;
    if (clock == "windows_qpc") {
        LARGE_INTEGER ticks{}, frequency{};
        if (!QueryPerformanceCounter(&ticks) || !QueryPerformanceFrequency(&frequency) ||
            ticks.QuadPart < 0 || frequency.QuadPart <= 0) return 0;
        const auto count = static_cast<std::uint64_t>(ticks.QuadPart);
        const auto hz = static_cast<std::uint64_t>(frequency.QuadPart);
        constexpr std::uint64_t billion = 1'000'000'000ULL;
        if (hz > std::numeric_limits<std::uint64_t>::max() / billion ||
            count / hz > std::numeric_limits<std::uint64_t>::max() / billion) return 0;
        return (count / hz) * billion + ((count % hz) * billion) / hz;
    }
#elif defined(__linux__)
    if (clock == "posix_monotonic") {
        timespec now{};
        if (clock_gettime(CLOCK_MONOTONIC, &now) != 0 || now.tv_sec < 0 || now.tv_nsec < 0) return 0;
        return static_cast<std::uint64_t>(now.tv_sec) * 1'000'000'000ULL +
               static_cast<std::uint64_t>(now.tv_nsec);
    }
#endif
    return 0;
}

unsigned long ProcessId() noexcept {
#if defined(_WIN32)
    return GetCurrentProcessId();
#elif defined(__linux__)
    return static_cast<unsigned long>(getpid());
#else
    return 0;
#endif
}

const char* EventName(const PerformanceEvent event) noexcept {
    switch (event) {
    case PerformanceEvent::StartupComplete: return "startup_complete";
    case PerformanceEvent::TabCreated: return "tab_created";
    case PerformanceEvent::SessionRestored: return "session_restored";
    }
    return nullptr;
}

}  // namespace

void RecordPerformanceEvent(const PerformanceEvent event) noexcept {
    try {
        static const EventConfig config = ReadConfig();
        static std::atomic<unsigned> sequence{0};
        if (config.directory.empty() || config.clock.empty()) return;
        const char* name = EventName(event);
        if (!name) return;
        const auto stamp = MonotonicNanoseconds(config.clock);
        if (stamp == 0) return;
        const unsigned index = sequence.fetch_add(1, std::memory_order_relaxed);
        if (index >= 1024) return;
        const auto pid = ProcessId();
        const auto target = config.directory / "events" /
            ("native-" + std::to_string(pid) + "-" + std::to_string(stamp) + "-" + std::to_string(index) + ".json");
        auto temporary = target;
        temporary += ".tmp";
        // The harness creates the directory. A missing directory never causes writes elsewhere.
        std::ofstream output(temporary, std::ios::out | std::ios::trunc);
        if (!output) return;
        output << "{\"event\":\"" << name << "\",\"monotonic_ns\":" << stamp
               << ",\"pid\":" << pid << "}\n";
        output.close();
        std::error_code error;
        if (output) std::filesystem::rename(temporary, target, error);
        if (!output || error) std::filesystem::remove(temporary, error);
    } catch (...) {
        // Measurements must never interrupt browser operation.
    }
}

}  // namespace openbrowser::desktop
