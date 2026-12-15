#include "core/bookmarks/bookmark_manager.h"
#include "core/history/history_manager.h"

#include <iostream>
#include <filesystem>
#include <limits>
#include <string>

namespace {

int failures = 0;

void Require(const bool condition, const std::string& message) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

void TestHistoryRecordingAndDeduplication() {
    using namespace openbrowser::core;

    HistoryManager history;
    Require(history.TotalEntries() == 0, "Initial history should be empty");

    history.RecordVisit("https://github.com/SamDevlab/Openbrowser", "Openbrowser Repo");
    Require(history.TotalEntries() == 1, "Total entries should be 1");

    // Repeat visit to same URL
    history.RecordVisit("https://github.com/SamDevlab/Openbrowser", "Openbrowser - GitHub");
    Require(history.TotalEntries() == 1, "Deduplication should keep 1 entry");

    const auto results = history.Search("Openbrowser");
    Require(!results.empty(), "Search should find entry");
    Require(results[0].visit_count == 2, "Visit count should be 2");
    Require(results[0].title == "Openbrowser - GitHub", "Title should be updated to latest");
}

void TestHistorySearchAndRanking() {
    using namespace openbrowser::core;

    HistoryManager history;
    history.RecordVisit("https://duckduckgo.com", "DuckDuckGo Search");
    history.RecordVisit("https://news.ycombinator.com", "Hacker News");
    history.RecordVisit("https://news.ycombinator.com", "Hacker News");
    history.RecordVisit("https://news.ycombinator.com", "Hacker News");

    const auto hn_results = history.Search("news");
    Require(hn_results.size() == 1, "Search for news should yield 1 result");
    Require(hn_results[0].url == "https://news.ycombinator.com", "URL should match Hacker News");

    const auto all_results = history.Search("");
    Require(all_results.size() == 2, "Search all should yield 2 results");
    Require(all_results[0].url == "https://news.ycombinator.com", "Most visited should be ranked first");
}

void TestHistoryListLimitAndWorkspaceClear() {
    using namespace openbrowser::core;
    HistoryManager history;
    history.RecordVisit("https://example.com/a", "Work A", "work");
    history.RecordVisit("https://example.com/b", "Work B", "work");
    history.RecordVisit("https://example.com/a", "Personal A", "personal");
    Require(history.ListHistory(0).empty(), "Zero limit returns no entries");
    Require(history.ListHistory(2).size() == 2, "List honors limit");
    Require(history.ListHistory(100).size() == 3, "List includes all available entries");
    history.ClearWorkspaceHistory("work");
    const auto remaining = history.ListHistory();
    Require(remaining.size() == 1 && remaining[0].workspace_id == "personal",
            "Workspace clearing preserves other workspaces");
}

void TestBookmarkOperations() {
    using namespace openbrowser::core;

    BookmarkManager bookmarks;
    Require(bookmarks.TotalBookmarks() == 0, "Initial bookmarks should be 0");

    BookmarkItem bm;
    bm.id = "bm-1";
    bm.url = "https://example.com";
    bm.title = "Example Domain";
    bm.tags = {"sample", "test"};
    bm.workspace_id = "work";

    Require(bookmarks.AddBookmark(bm), "AddBookmark should succeed");
    Require(bookmarks.IsBookmarked("https://example.com"), "IsBookmarked should be true");

    // Duplicate addition should be prevented
    Require(!bookmarks.AddBookmark(bm), "Duplicate bookmark URL should fail");

    const auto work_bms = bookmarks.ListBookmarks("work");
    Require(work_bms.size() == 1, "Work workspace bookmarks should have 1 item");

    const auto personal_bms = bookmarks.ListBookmarks("personal");
    Require(personal_bms.empty(), "Personal workspace bookmarks should be empty");

    Require(bookmarks.RemoveBookmark("bm-1"), "RemoveBookmark should succeed");
    Require(!bookmarks.IsBookmarked("https://example.com"), "IsBookmarked should now be false");
    Require(bookmarks.TotalBookmarks() == 0, "Total bookmarks should be 0 after removal");
}

}  // namespace

void TestHistoryPrivacyControls() {
    using namespace openbrowser::core;
    const auto path = std::filesystem::temp_directory_path() / "openbrowser_history_privacy_test.json";
    const auto backup = std::filesystem::path(path.string() + ".bak");
    std::error_code ec;
    std::filesystem::remove(path, ec);
    std::filesystem::remove(backup, ec);
    HistoryManager history;
    history.SetAutoSavePath(path);
    history.RecordVisit("https://default.test", "Default");
    history.RecordVisit("https://work.test", "Work", "work");
    history.RecordVisit("https://personal.test", "Personal", "personal");
    Require(history.ListWorkspaceHistory("default").size() == 1 && history.ListWorkspaceHistory("work").size() == 1,
        "Workspace history is isolated, including legacy default entries");
    Require(std::filesystem::exists(backup), "History recovery copy exists before clearing");
    Require(history.ConfigureRetention(false, 0), "Disable recording");
    history.RecordVisit("https://ignored.test", "Ignored", "work");
    Require(history.TotalEntries() == 3, "Disabled history does not record visits");
    Require(history.ClearHistoryData("work"), "Clear workspace history from disk");
    Require(!std::filesystem::exists(backup), "Clearing removes recovery data");
    HistoryManager reloaded;
    Require(reloaded.LoadFromFile(path) && reloaded.ListWorkspaceHistory("work").empty() &&
        reloaded.ListWorkspaceHistory("personal").size() == 1, "Clearing survives reload without affecting other workspaces");
    Require(reloaded.PruneBefore(0), "Prune preserves recent entries");
    Require(reloaded.PruneBefore(std::numeric_limits<std::int64_t>::max()) && reloaded.TotalEntries() == 0,
        "Retention pruning removes expired entries");
    std::filesystem::remove(path, ec);
    std::filesystem::remove(backup, ec);
}

int main() {
    TestHistoryPrivacyControls();
    TestHistoryRecordingAndDeduplication();
    TestHistorySearchAndRanking();
    TestHistoryListLimitAndWorkspaceClear();
    TestBookmarkOperations();

    if (failures != 0) {
        std::cerr << "history_bookmark_tests failed with " << failures << " failures.\n";
        return 1;
    }

    std::cout << "All history and bookmark tests passed!\n";
    return 0;
}
