#include "core/settings/settings_manager.h"

#include "core/navigation/internal_urls.h"
#include "core/storage/atomic_file_store.h"
#include "core/storage/json_helper.h"

#include <string>
#include <string_view>
#include <utility>

namespace openbrowser::core {

namespace {

bool IsValidSettingsDocument(const std::string_view content) {
    const auto root = storage::ParseJson(content);
    if (!root.has_value() || root->type != storage::JsonValue::Type::Object) {
        return false;
    }
    if (root->GetSizeT("schema_version", 0) != 1) {
        return false;
    }

    const auto* search_name = root->Find("search_provider_name");
    const auto* search_url = root->Find("search_url_template");
    const auto* restore = root->Find("restore_session_on_startup");
    const auto* home = root->Find("home_page_url");
    const auto* downloads = root->Find("downloads_directory");

    // Aura keys are intentionally optional. Existing v0.2 settings documents
    // must continue loading and receive the new defaults without migration.
    return search_name != nullptr && search_name->type == storage::JsonValue::Type::String &&
           search_url != nullptr && search_url->type == storage::JsonValue::Type::String &&
           restore != nullptr && restore->type == storage::JsonValue::Type::Bool &&
           home != nullptr && home->type == storage::JsonValue::Type::String &&
           downloads != nullptr && downloads->type == storage::JsonValue::Type::String;
}

std::string NormalizeTheme(std::string value) {
    if (value == "dark" || value == "light" || value == "system") {
        return value;
    }
    return "dark";
}

std::string NormalizeLanguagePreference(std::string value) {
    if (value == "system" || value == "en-US" || value == "pt-BR") {
        return value;
    }
    return "system";
}

std::string NormalizeAccent(std::string value) {
    if (value == "violet" || value == "blue" || value == "rose" || value == "green") {
        return value;
    }
    return "violet";
}

std::string NormalizeSidebarState(std::string value) {
    if (value == "compact" || value == "expanded" || value == "hidden") {
        return value;
    }
    return "compact";
}

std::string NormalizeWallpaper(std::string value) {
    if (value == "aura" || value == "midnight" || value == "soft") {
        return value;
    }
    return "aura";
}

std::size_t NormalizeRetention(std::size_t days) {
    return days == 7 || days == 30 || days == 90 || days == 365 ? days : 0;
}

}  // namespace

SettingsManager::SettingsManager(BrowserSettings settings)
    : settings_(std::move(settings)) {
    settings_.language_preference = NormalizeLanguagePreference(std::move(settings_.language_preference));
}

const BrowserSettings& SettingsManager::Settings() const noexcept {
    return settings_;
}

void SettingsManager::UpdateSettings(BrowserSettings settings) {
    settings.language_preference = NormalizeLanguagePreference(std::move(settings.language_preference));
    settings.appearance_theme = NormalizeTheme(std::move(settings.appearance_theme));
    settings.appearance_accent = NormalizeAccent(std::move(settings.appearance_accent));
    settings.aura_sidebar_state = NormalizeSidebarState(std::move(settings.aura_sidebar_state));
    settings.new_tab_wallpaper = NormalizeWallpaper(std::move(settings.new_tab_wallpaper));
    settings.history_retention_days = NormalizeRetention(settings.history_retention_days);
    settings_ = std::move(settings);
    TriggerAutoSave();
}

void SettingsManager::SetSearchProvider(std::string name, std::string url_template) {
    if (!url_template.empty()) {
        settings_.search_provider_name = std::move(name);
        settings_.search_url_template = std::move(url_template);
        TriggerAutoSave();
    }
}

void SettingsManager::SetRestoreSessionOnStartup(const bool restore) {
    settings_.restore_session_on_startup = restore;
    TriggerAutoSave();
}

void SettingsManager::SetHomePageUrl(std::string url) {
    if (!url.empty()) {
        settings_.home_page_url = std::move(url);
        TriggerAutoSave();
    }
}

void SettingsManager::SetDownloadsDirectory(std::string dir) {
    settings_.downloads_directory = std::move(dir);
    TriggerAutoSave();
}

void SettingsManager::SetAutoSavePath(std::filesystem::path path) {
    auto_save_path_ = std::move(path);
}

const std::filesystem::path& SettingsManager::AutoSavePath() const noexcept {
    return auto_save_path_;
}

void SettingsManager::TriggerAutoSave() const {
    if (!auto_save_path_.empty()) {
        static_cast<void>(SaveToFile(auto_save_path_));
    }
}

std::string SettingsManager::Serialize() const {
    std::string out;
    out.reserve(512);
    out += "{\n  \"schema_version\": 1,\n";
    out += "  \"search_provider_name\": "; storage::EscapeJsonString(settings_.search_provider_name, out); out += ",\n";
    out += "  \"search_url_template\": "; storage::EscapeJsonString(settings_.search_url_template, out); out += ",\n";
    out += "  \"restore_session_on_startup\": " + std::string(settings_.restore_session_on_startup ? "true" : "false") + ",\n";
    out += "  \"home_page_url\": "; storage::EscapeJsonString(settings_.home_page_url, out); out += ",\n";
    out += "  \"downloads_directory\": "; storage::EscapeJsonString(settings_.downloads_directory, out); out += ",\n";
    out += "  \"language_preference\": "; storage::EscapeJsonString(settings_.language_preference, out); out += ",\n";
    out += "  \"appearance_theme\": "; storage::EscapeJsonString(settings_.appearance_theme, out); out += ",\n";
    out += "  \"appearance_accent\": "; storage::EscapeJsonString(settings_.appearance_accent, out); out += ",\n";
    out += "  \"aura_sidebar_state\": "; storage::EscapeJsonString(settings_.aura_sidebar_state, out); out += ",\n";
    out += "  \"new_tab_wallpaper\": "; storage::EscapeJsonString(settings_.new_tab_wallpaper, out); out += ",\n";
    out += "  \"new_tab_show_shortcuts\": " + std::string(settings_.new_tab_show_shortcuts ? "true" : "false") + ",\n";
    out += "  \"new_tab_show_context\": " + std::string(settings_.new_tab_show_context ? "true" : "false") + ",\n";
    out += "  \"history_recording_enabled\": " + std::string(settings_.history_recording_enabled ? "true" : "false") + ",\n";
    out += "  \"history_retention_days\": " + std::to_string(settings_.history_retention_days) + "\n";
    out += "}\n";
    return out;
}

bool SettingsManager::Deserialize(const std::string_view json) {
    if (!IsValidSettingsDocument(json)) {
        return false;
    }

    const auto root = storage::ParseJson(json);
    if (!root.has_value()) {
        return false;
    }

    const auto search_name = root->GetString("search_provider_name", "DuckDuckGo");
    const auto search_url = root->GetString("search_url_template", "https://duckduckgo.com/?q=%s");
    const auto restore_session = root->GetBool("restore_session_on_startup", true);
    const auto home_page = root->GetString("home_page_url", std::string(navigation::kNewTabUrl));
    const auto downloads_dir = root->GetString("downloads_directory", "");

    settings_.search_provider_name = search_name.empty() ? "DuckDuckGo" : search_name;
    settings_.search_url_template = search_url.empty() ? "https://duckduckgo.com/?q=%s" : search_url;
    settings_.restore_session_on_startup = restore_session;
    settings_.home_page_url = home_page.empty() ? std::string(navigation::kNewTabUrl) : home_page;
    settings_.downloads_directory = downloads_dir;
    settings_.language_preference = NormalizeLanguagePreference(root->GetString("language_preference", "system"));

    settings_.appearance_theme = NormalizeTheme(root->GetString("appearance_theme", "dark"));
    settings_.appearance_accent = NormalizeAccent(root->GetString("appearance_accent", "violet"));
    settings_.aura_sidebar_state = NormalizeSidebarState(root->GetString("aura_sidebar_state", "compact"));
    settings_.new_tab_wallpaper = NormalizeWallpaper(root->GetString("new_tab_wallpaper", "aura"));
    settings_.new_tab_show_shortcuts = root->GetBool("new_tab_show_shortcuts", true);
    settings_.new_tab_show_context = root->GetBool("new_tab_show_context", true);
    settings_.history_recording_enabled = root->GetBool("history_recording_enabled", true);
    settings_.history_retention_days = NormalizeRetention(root->GetSizeT("history_retention_days", 0));

    return true;
}

bool SettingsManager::SaveToFile(const std::filesystem::path& path) const {
    if (path.empty()) return false;
    const auto json = Serialize();
    const auto result = storage::AtomicWriteFile(path, json, /*keep_backup=*/true);
    return result.success;
}

bool SettingsManager::LoadFromFile(const std::filesystem::path& path) {
    if (path.empty()) return false;
    const auto result = storage::ReadFileWithBackupRecovery(path, IsValidSettingsDocument);

    if (!result.success) {
        return false;
    }
    return Deserialize(result.content);
}

}  // namespace openbrowser::core
