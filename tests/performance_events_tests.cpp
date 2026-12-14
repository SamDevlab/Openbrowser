#include "../apps/desktop/performance_events.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <system_error>

#if defined(_WIN32)
#include <windows.h>
#elif defined(__linux__)
#include <unistd.h>
#endif

namespace {

unsigned long ProcessId() {
#if defined(_WIN32)
    return GetCurrentProcessId();
#else
    return static_cast<unsigned long>(getpid());
#endif
}

bool SetEnvironment(const char* name, const std::filesystem::path& value) {
#if defined(_WIN32)
    std::wstring wide_name;
    for (const char* p = name; *p; ++p) wide_name.push_back(static_cast<wchar_t>(*p));
    return SetEnvironmentVariableW(wide_name.c_str(), value.c_str()) != 0;
#else
    return setenv(name, value.c_str(), 1) == 0;
#endif
}

}  // namespace

int main(int argc, char** argv) {
    using namespace openbrowser::desktop;
    const bool disabled = argc > 1 && std::string(argv[1]) == "--disabled";
    const auto root = std::filesystem::temp_directory_path() /
        ("openbrowser-performance-events-test-" + std::to_string(ProcessId()));
    std::error_code error;
    if (!std::filesystem::create_directory(root, error)) return 1;
    const auto events = root / "events";
    if (!std::filesystem::create_directory(events, error)) return 1;
#if defined(_WIN32)
    const auto clock = std::filesystem::path("windows_qpc");
#else
    const auto clock = std::filesystem::path("posix_monotonic");
#endif
    if (!SetEnvironment("OPENBROWSER_PERF_RUN_DIR", root) ||
        !SetEnvironment("OPENBROWSER_PERF_CLOCK", disabled ? std::filesystem::path("unsupported") : clock)) return 1;
    RecordPerformanceEvent(PerformanceEvent::StartupComplete);
    RecordPerformanceEvent(PerformanceEvent::TabCreated);
    RecordPerformanceEvent(PerformanceEvent::SessionRestored);
    std::size_t count = 0;
    bool startup = false, tab = false, restored = false;
    for (const auto& entry : std::filesystem::directory_iterator(events)) {
        ++count;
        std::ifstream input(entry.path());
        const std::string record{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
        startup |= record.find("\"startup_complete\"") != std::string::npos;
        tab |= record.find("\"tab_created\"") != std::string::npos;
        restored |= record.find("\"session_restored\"") != std::string::npos;
        if (record.find("\"monotonic_ns\":") == std::string::npos) return 1;
        input.close();
        std::filesystem::remove(entry.path(), error);
    }
    std::filesystem::remove(events, error);
    std::filesystem::remove(root, error);
    if (disabled ? count != 0 : (count != 3 || !startup || !tab || !restored)) {
        std::cerr << "Unexpected performance event output\n";
        return 1;
    }
    return 0;
}
