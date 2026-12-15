#include "settings_panel.h"

#include "aura_sidebar.h"
#include "cef_browser_engine.h"
#include "panel_localization.h"
#include "system_ui_language.h"
#include "core/navigation/internal_urls.h"
#include "core/settings/aura_preferences.h"
#include "core/workspaces/workspace_manager.h"

#include "include/views/cef_box_layout.h"
#include "include/views/cef_label_button.h"
#include "include/views/cef_textfield.h"
#include "include/wrapper/cef_helpers.h"

#include <array>
#include <cctype>
#include <initializer_list>
#include <string>
#include <utility>

namespace openbrowser::desktop {
namespace {

class PassiveButtonDelegate final : public CefButtonDelegate {
public:
    void OnButtonPressed(CefRefPtr<CefButton> /*button*/) override {
        CEF_REQUIRE_UI_THREAD();
    }

private:
    IMPLEMENT_REFCOUNTING(PassiveButtonDelegate);
};

CefRefPtr<CefPanel> CreateRow() {
    CefRefPtr<CefPanel> row = CefPanel::CreatePanel(nullptr);
    CefBoxLayoutSettings settings{};
    settings.horizontal = 1;
    settings.between_child_spacing = 6;
    settings.cross_axis_alignment = CEF_AXIS_ALIGNMENT_CENTER;
    row->SetToBoxLayout(settings);
    return row;
}

using core::localization::Locale;
using core::localization::Translate;

Locale SettingsLocale(const core::BrowserSettings& settings) {
    return core::localization::ResolveLanguagePreference(settings.language_preference, SystemUiLocale());
}

std::string DisplayValue(const Locale locale, std::string value) {
    constexpr std::array<std::string_view, 14> known{
        "dark", "light", "system", "violet", "blue", "rose", "green",
        "compact", "expanded", "hidden", "aura", "midnight", "soft", "on"};
    for (const auto item : known) {
        if (value == item) return Translate(locale, "settings.value." + value);
    }
    if (value == "inherit" || value == "focus" || value == "calm" || value == "contrast")
        return Translate(locale, "settings.value." + value);
    if (value == "off") return Translate(locale, "settings.value.off");
    if (!value.empty()) {
        value.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(value.front())));
    }
    return value;
}

std::string CycleValue(
    const std::string& current,
    const std::initializer_list<const char*> values) {
    if (values.size() == 0) {
        return current;
    }

    auto it = values.begin();
    for (; it != values.end(); ++it) {
        if (current == *it) {
            auto next = it;
            ++next;
            return next == values.end() ? std::string(*values.begin()) : std::string(*next);
        }
    }
    return std::string(*values.begin());
}

std::string LanguageLabel(const Locale locale, const std::string& preference) {
    if (preference == "en-US") return "English (US)";
    if (preference == "pt-BR") return "Portugu\xc3\xaas (Brasil)";
    return Translate(locale, "settings.system_default");
}

std::string SettingValue(const Locale locale, const std::string_view key, const std::string& value) {
    const core::localization::Argument argument{"value", value};
    return Translate(locale, key, std::span(&argument, 1));
}

}  // namespace

void ApplyAuraPreferences(const core::BrowserSettings& settings) {
    SetPanelLocale(SettingsLocale(settings));
    ApplyGlobalAuraSidebarState(settings.aura_sidebar_state);

    if (auto* engine = CefBrowserEngine::ActiveInstance(); engine != nullptr) {
        engine->SetNewTabAppearance({
            .theme = settings.appearance_theme,
            .accent = settings.appearance_accent,
            .wallpaper = settings.new_tab_wallpaper,
            .show_shortcuts = settings.new_tab_show_shortcuts,
            .show_context = settings.new_tab_show_context,
            .locale = SettingsLocale(settings),
        });
    }
}

class SettingsPanel::ActionDelegate final : public CefButtonDelegate {
public:
    ActionDelegate(SettingsPanel& panel, const Action action)
        : panel_(panel), action_(action) {}

    void OnButtonPressed(CefRefPtr<CefButton> /*button*/) override {
        CEF_REQUIRE_UI_THREAD();
        panel_.HandleAction(action_);
    }

private:
    SettingsPanel& panel_;
    Action action_;

    IMPLEMENT_REFCOUNTING(ActionDelegate);
};

SettingsPanel::SettingsPanel(
    core::SettingsManager& settings_manager,
    SettingsChangedCallback on_settings_changed,
    core::WorkspaceManager* workspace_manager)
    : settings_manager_(settings_manager),
      workspace_manager_(workspace_manager),
      on_settings_changed_(std::move(on_settings_changed)) {
    panel_ = CefPanel::CreatePanel(nullptr);
    CefBoxLayoutSettings panel_settings{};
    panel_settings.horizontal = 0;
    panel_settings.between_child_spacing = 6;
    panel_settings.inside_border_horizontal_spacing = 10;
    panel_settings.inside_border_vertical_spacing = 8;
    panel_settings.cross_axis_alignment = CEF_AXIS_ALIGNMENT_STRETCH;
    layout_ = panel_->SetToBoxLayout(panel_settings);

    const auto make_button = [this](const Action action, const std::string& text) {
        CefRefPtr<CefButtonDelegate> delegate(new ActionDelegate(*this, action));
        delegates_.push_back(delegate);
        return CefLabelButton::CreateLabelButton(delegate, text);
    };
    const auto make_passive = [](const std::string& text) {
        auto label = CefLabelButton::CreateLabelButton(new PassiveButtonDelegate(), text);
        label->SetEnabled(false);
        return label;
    };
    const auto bind_text = [this](CefRefPtr<CefLabelButton> label, const char* key) {
        static_labels_.emplace_back(label, key);
        return label;
    };

    CefRefPtr<CefPanel> header = CreateRow();
    CefRefPtr<CefBoxLayout> header_layout = header->GetLayout()->AsBoxLayout();
    CefRefPtr<CefLabelButton> title = bind_text(make_passive(""), "settings.personalization");
    CefRefPtr<CefLabelButton> close = bind_text(make_button(Action::Close, ""), "action.close");
    header->AddChildView(title);
    if (header_layout) {
        header_layout->SetFlexForView(title, 1);
    }
    header->AddChildView(close);
    if (header_layout) {
        header_layout->SetFlexForView(close, 0);
    }
    panel_->AddChildView(header);
    layout_->SetFlexForView(header, 0);

    CefRefPtr<CefLabelButton> appearance_label = bind_text(make_passive(""), "settings.appearance");
    panel_->AddChildView(appearance_label);
    layout_->SetFlexForView(appearance_label, 0);

    CefRefPtr<CefPanel> appearance_row = CreateRow();
    CefRefPtr<CefBoxLayout> appearance_layout = appearance_row->GetLayout()->AsBoxLayout();
    theme_button_ = make_button(Action::CycleTheme, "Theme: Dark");
    accent_button_ = make_button(Action::CycleAccent, "Accent: Violet");
    sidebar_state_button_ = make_button(Action::CycleSidebarState, "Sidebar default: Compact");
    appearance_row->AddChildView(theme_button_);
    appearance_row->AddChildView(accent_button_);
    appearance_row->AddChildView(sidebar_state_button_);
    if (appearance_layout) {
        appearance_layout->SetFlexForView(theme_button_, 1);
        appearance_layout->SetFlexForView(accent_button_, 1);
        appearance_layout->SetFlexForView(sidebar_state_button_, 1);
    }
    panel_->AddChildView(appearance_row);
    layout_->SetFlexForView(appearance_row, 0);

    workspace_pack_button_ = make_button(Action::CycleWorkspacePack, "");
    workspace_pack_button_->SetTooltipText("");
    workspace_pack_button_->SetEnabled(workspace_manager_ != nullptr);
    panel_->AddChildView(workspace_pack_button_);
    layout_->SetFlexForView(workspace_pack_button_, 0);

    CefRefPtr<CefPanel> new_tab_row = CreateRow();
    CefRefPtr<CefBoxLayout> new_tab_layout = new_tab_row->GetLayout()->AsBoxLayout();
    wallpaper_button_ = make_button(Action::CycleWallpaper, "Wallpaper: Aura");
    shortcuts_button_ = make_button(Action::ToggleNewTabShortcuts, "Quick access: On");
    context_button_ = make_button(Action::ToggleNewTabContext, "Browser hints: On");
    new_tab_row->AddChildView(wallpaper_button_);
    new_tab_row->AddChildView(shortcuts_button_);
    new_tab_row->AddChildView(context_button_);
    if (new_tab_layout) {
        new_tab_layout->SetFlexForView(wallpaper_button_, 1);
        new_tab_layout->SetFlexForView(shortcuts_button_, 1);
        new_tab_layout->SetFlexForView(context_button_, 1);
    }
    panel_->AddChildView(new_tab_row);
    layout_->SetFlexForView(new_tab_row, 0);

    language_button_ = make_button(Action::CycleLanguage, "Language: System default");
    panel_->AddChildView(language_button_);
    layout_->SetFlexForView(language_button_, 0);

    CefRefPtr<CefLabelButton> browser_label = bind_text(make_passive(""), "settings.behavior");
    panel_->AddChildView(browser_label);
    layout_->SetFlexForView(browser_label, 0);

    restore_session_button_ = make_button(Action::ToggleRestoreSession, "Restore previous session: On");
    panel_->AddChildView(restore_session_button_);
    layout_->SetFlexForView(restore_session_button_, 0);
    history_recording_button_ = make_button(Action::ToggleHistoryRecording, "");
    history_retention_button_ = make_button(Action::CycleHistoryRetention, "");
    history_recording_button_->SetTooltipText("");
    history_retention_button_->SetTooltipText("");
    panel_->AddChildView(history_recording_button_);
    panel_->AddChildView(history_retention_button_);
    layout_->SetFlexForView(history_recording_button_, 0);
    layout_->SetFlexForView(history_retention_button_, 0);

    CefRefPtr<CefPanel> home_row = CreateRow();
    CefRefPtr<CefBoxLayout> home_layout = home_row->GetLayout()->AsBoxLayout();
    home_page_field_ = CefTextfield::CreateTextfield(nullptr);
    CefRefPtr<CefLabelButton> save_home = bind_text(make_button(Action::SaveHomePage, ""), "settings.save_home");
    home_row->AddChildView(home_page_field_);
    if (home_layout) {
        home_layout->SetFlexForView(home_page_field_, 1);
    }
    home_row->AddChildView(save_home);
    if (home_layout) {
        home_layout->SetFlexForView(save_home, 0);
    }
    panel_->AddChildView(home_row);
    layout_->SetFlexForView(home_row, 0);

    CefRefPtr<CefPanel> search_name_row = CreateRow();
    CefRefPtr<CefBoxLayout> search_name_layout = search_name_row->GetLayout()->AsBoxLayout();
    search_provider_field_ = CefTextfield::CreateTextfield(nullptr);
    search_name_row->AddChildView(search_provider_field_);
    if (search_name_layout) {
        search_name_layout->SetFlexForView(search_provider_field_, 1);
    }
    panel_->AddChildView(search_name_row);
    layout_->SetFlexForView(search_name_row, 0);

    CefRefPtr<CefPanel> search_url_row = CreateRow();
    CefRefPtr<CefBoxLayout> search_url_layout = search_url_row->GetLayout()->AsBoxLayout();
    search_url_field_ = CefTextfield::CreateTextfield(nullptr);
    CefRefPtr<CefLabelButton> save_search = bind_text(make_button(Action::SaveSearchProvider, ""), "settings.save_search");
    search_url_row->AddChildView(search_url_field_);
    if (search_url_layout) {
        search_url_layout->SetFlexForView(search_url_field_, 1);
    }
    search_url_row->AddChildView(save_search);
    if (search_url_layout) {
        search_url_layout->SetFlexForView(save_search, 0);
    }
    panel_->AddChildView(search_url_row);
    layout_->SetFlexForView(search_url_row, 0);

    CefRefPtr<CefPanel> downloads_row = CreateRow();
    CefRefPtr<CefBoxLayout> downloads_layout = downloads_row->GetLayout()->AsBoxLayout();
    downloads_directory_field_ = CefTextfield::CreateTextfield(nullptr);
    CefRefPtr<CefLabelButton> save_downloads = bind_text(make_button(Action::SaveDownloadsDirectory, ""), "settings.save_downloads");
    downloads_row->AddChildView(downloads_directory_field_);
    if (downloads_layout) {
        downloads_layout->SetFlexForView(downloads_directory_field_, 1);
    }
    downloads_row->AddChildView(save_downloads);
    if (downloads_layout) {
        downloads_layout->SetFlexForView(save_downloads, 0);
    }
    panel_->AddChildView(downloads_row);
    layout_->SetFlexForView(downloads_row, 0);

    CefRefPtr<CefPanel> footer = CreateRow();
    CefRefPtr<CefBoxLayout> footer_layout = footer->GetLayout()->AsBoxLayout();
    status_label_ = make_passive("");
    CefRefPtr<CefLabelButton> reset = bind_text(make_button(Action::ResetDefaults, ""), "settings.reset");
    footer->AddChildView(status_label_);
    if (footer_layout) {
        footer_layout->SetFlexForView(status_label_, 1);
    }
    footer->AddChildView(reset);
    if (footer_layout) {
        footer_layout->SetFlexForView(reset, 0);
    }
    panel_->AddChildView(footer);
    layout_->SetFlexForView(footer, 0);

    RefreshFromSettings();
    SetStatus("settings.stored");
    ApplyAuraPreferences(core::ResolveAuraSettings(settings_manager_.Settings(), workspace_manager_
        ? workspace_manager_->FindWorkspace(workspace_manager_->ActiveWorkspaceId()) : nullptr));
    panel_->SetVisible(false);
}

SettingsPanel::~SettingsPanel() = default;

CefRefPtr<CefPanel> SettingsPanel::View() const noexcept {
    return panel_;
}

void SettingsPanel::SetVisible(const bool visible) {
    CEF_REQUIRE_UI_THREAD();
    if (!panel_) {
        return;
    }
    const bool was_visible = panel_->IsVisible();
    if (visible) {
        RefreshFromSettings();
    }
    panel_->SetVisible(visible);
    if (const auto parent = panel_->GetParentView(); parent) {
        if (const auto parent_panel = parent->AsPanel(); parent_panel) {
            parent_panel->Layout();
        }
    }
    if (was_visible != panel_->IsVisible() && on_visibility_changed_) {
        on_visibility_changed_(panel_->IsVisible());
    }
}

void SettingsPanel::SetVisibilityChangedCallback(VisibilityChangedCallback callback) {
    on_visibility_changed_ = std::move(callback);
}

bool SettingsPanel::IsVisible() const {
    return panel_ && panel_->IsVisible();
}

void SettingsPanel::ToggleVisibility() {
    CEF_REQUIRE_UI_THREAD();
    SetVisible(!IsVisible());
}

void SettingsPanel::RefreshFromSettings() {
    CEF_REQUIRE_UI_THREAD();
    const auto& settings = settings_manager_.Settings();
    const auto locale = SettingsLocale(settings);
    for (const auto& [label, key] : static_labels_) {
        label->SetText(Translate(locale, key));
    }
    if (home_page_field_) home_page_field_->SetPlaceholderText(Translate(locale, "settings.home_placeholder"));
    if (search_provider_field_) search_provider_field_->SetPlaceholderText(Translate(locale, "settings.search_name_placeholder"));
    if (search_url_field_) search_url_field_->SetPlaceholderText(Translate(locale, "settings.search_url_placeholder"));
    if (downloads_directory_field_) downloads_directory_field_->SetPlaceholderText(Translate(locale, "settings.downloads_placeholder"));

    if (theme_button_) {
        theme_button_->SetText(SettingValue(locale, "settings.theme", DisplayValue(locale, settings.appearance_theme)));
    }
    if (accent_button_) {
        accent_button_->SetText(SettingValue(locale, "settings.accent", DisplayValue(locale, settings.appearance_accent)));
    }
    if (sidebar_state_button_) {
        sidebar_state_button_->SetText(SettingValue(locale, "settings.sidebar", DisplayValue(locale, settings.aura_sidebar_state)));
    }
    if (workspace_pack_button_) workspace_pack_button_->SetTooltipText(Translate(locale, "settings.workspace_pack_hint"));
    if (history_recording_button_) history_recording_button_->SetTooltipText(Translate(locale, "settings.history_recording_hint"));
    if (history_retention_button_) history_retention_button_->SetTooltipText(Translate(locale, "settings.history_retention_hint"));
    if (workspace_pack_button_ && workspace_manager_) {
        const auto* workspace = workspace_manager_->FindWorkspace(workspace_manager_->ActiveWorkspaceId());
        workspace_pack_button_->SetText(workspace ? SettingValue(locale, "settings.workspace_pack", DisplayValue(locale, workspace->aura_theme_pack))
                                                 : Translate(locale, "settings.workspace_pack_unavailable"));
    }
    if (history_recording_button_)
        history_recording_button_->SetText(SettingValue(locale, "settings.history_recording", Translate(locale, settings.history_recording_enabled ? "settings.value.on" : "settings.value.off")));
    if (history_retention_button_)
        history_retention_button_->SetText(settings.history_retention_days
            ? SettingValue(locale, "settings.history_retention", std::to_string(settings.history_retention_days) + " " + Translate(locale, "settings.days"))
            : SettingValue(locale, "settings.history_retention", Translate(locale, "settings.unlimited")));
    if (wallpaper_button_) {
        wallpaper_button_->SetText(SettingValue(locale, "settings.wallpaper", DisplayValue(locale, settings.new_tab_wallpaper)));
    }
    if (language_button_) {
        language_button_->SetText(SettingValue(locale, "settings.language_value", LanguageLabel(locale, settings.language_preference)));
    }
    if (shortcuts_button_) {
        shortcuts_button_->SetText(SettingValue(locale, "settings.shortcuts",
            Translate(locale, settings.new_tab_show_shortcuts ? "settings.value.on" : "settings.value.off")));
    }
    if (context_button_) {
        context_button_->SetText(SettingValue(locale, "settings.hints",
            Translate(locale, settings.new_tab_show_context ? "settings.value.on" : "settings.value.off")));
    }
    if (restore_session_button_) {
        restore_session_button_->SetText(SettingValue(locale, "settings.restore",
            Translate(locale, settings.restore_session_on_startup ? "settings.value.on" : "settings.value.off")));
    }
    if (home_page_field_) {
        home_page_field_->SetText(settings.home_page_url);
    }
    if (search_provider_field_) {
        search_provider_field_->SetText(settings.search_provider_name);
    }
    if (search_url_field_) {
        search_url_field_->SetText(settings.search_url_template);
    }
    if (downloads_directory_field_) {
        downloads_directory_field_->SetText(settings.downloads_directory);
    }
}

void SettingsPanel::HandleAction(const Action action) {
    CEF_REQUIRE_UI_THREAD();

    switch (action) {
        case Action::CycleWorkspacePack: {
            if (!workspace_manager_) return;
            const auto& id = workspace_manager_->ActiveWorkspaceId();
            const auto* workspace = workspace_manager_->FindWorkspace(id);
            if (!workspace || !workspace_manager_->SetAuraThemePack(id, CycleValue(workspace->aura_theme_pack,
                {"inherit", "focus", "calm", "contrast"}))) {
                SetStatus("settings.workspace_pack_failed");
                return;
            }
            NotifySettingsChanged("settings.workspace_pack_saved");
            return;
        }
        case Action::ToggleHistoryRecording: {
            auto updated = settings_manager_.Settings();
            updated.history_recording_enabled = !updated.history_recording_enabled;
            settings_manager_.UpdateSettings(std::move(updated));
            NotifySettingsChanged("settings.history_recording_saved");
            return;
        }
        case Action::CycleHistoryRetention: {
            auto updated = settings_manager_.Settings();
            const auto days = updated.history_retention_days;
            updated.history_retention_days = days == 0 ? 7 : days == 7 ? 30 : days == 30 ? 90 : days == 90 ? 365 : 0;
            settings_manager_.UpdateSettings(std::move(updated));
            NotifySettingsChanged("settings.history_retention_saved");
            return;
        }
        case Action::CycleTheme: {
            auto updated = settings_manager_.Settings();
            updated.appearance_theme = CycleValue(updated.appearance_theme, {"dark", "light", "system"});
            settings_manager_.UpdateSettings(std::move(updated));
            NotifySettingsChanged("settings.theme_saved");
            return;
        }
        case Action::CycleAccent: {
            auto updated = settings_manager_.Settings();
            updated.appearance_accent = CycleValue(
                updated.appearance_accent, {"violet", "blue", "rose", "green"});
            settings_manager_.UpdateSettings(std::move(updated));
            NotifySettingsChanged("settings.accent_saved");
            return;
        }
        case Action::CycleSidebarState: {
            auto updated = settings_manager_.Settings();
            updated.aura_sidebar_state = CycleValue(
                updated.aura_sidebar_state, {"compact", "expanded", "hidden"});
            settings_manager_.UpdateSettings(std::move(updated));
            NotifySettingsChanged("settings.sidebar_saved");
            return;
        }
        case Action::CycleWallpaper: {
            auto updated = settings_manager_.Settings();
            updated.new_tab_wallpaper = CycleValue(
                updated.new_tab_wallpaper, {"aura", "midnight", "soft"});
            settings_manager_.UpdateSettings(std::move(updated));
            NotifySettingsChanged("settings.wallpaper_saved");
            return;
        }
        case Action::CycleLanguage: {
            auto updated = settings_manager_.Settings();
            updated.language_preference = CycleValue(
                updated.language_preference, {"system", "en-US", "pt-BR"});
            settings_manager_.UpdateSettings(std::move(updated));
            NotifySettingsChanged("settings.language_saved");
            return;
        }
        case Action::ToggleNewTabShortcuts: {
            auto updated = settings_manager_.Settings();
            updated.new_tab_show_shortcuts = !updated.new_tab_show_shortcuts;
            settings_manager_.UpdateSettings(std::move(updated));
            NotifySettingsChanged("settings.shortcuts_saved");
            return;
        }
        case Action::ToggleNewTabContext: {
            auto updated = settings_manager_.Settings();
            updated.new_tab_show_context = !updated.new_tab_show_context;
            settings_manager_.UpdateSettings(std::move(updated));
            NotifySettingsChanged("settings.hints_saved");
            return;
        }
        case Action::ToggleRestoreSession:
            settings_manager_.SetRestoreSessionOnStartup(
                !settings_manager_.Settings().restore_session_on_startup);
            NotifySettingsChanged("settings.startup_saved");
            return;

        case Action::SaveHomePage: {
            std::string value = home_page_field_ ? home_page_field_->GetText().ToString() : std::string{};
            if (value.empty()) {
                value = std::string(core::navigation::kNewTabUrl);
            }
            settings_manager_.SetHomePageUrl(std::move(value));
            NotifySettingsChanged("settings.home_saved");
            return;
        }

        case Action::SaveSearchProvider: {
            std::string name = search_provider_field_ ? search_provider_field_->GetText().ToString() : std::string{};
            std::string url = search_url_field_ ? search_url_field_->GetText().ToString() : std::string{};
            if (url.empty()) {
                SetStatus("settings.search_empty");
                return;
            }
            if (name.empty()) {
                name = "Custom";
            }
            settings_manager_.SetSearchProvider(std::move(name), std::move(url));
            NotifySettingsChanged("settings.search_saved");
            return;
        }

        case Action::SaveDownloadsDirectory: {
            std::string value = downloads_directory_field_
                ? downloads_directory_field_->GetText().ToString()
                : std::string{};
            settings_manager_.SetDownloadsDirectory(std::move(value));
            NotifySettingsChanged("settings.downloads_saved");
            return;
        }

        case Action::ResetDefaults:
            settings_manager_.UpdateSettings(core::BrowserSettings{});
            NotifySettingsChanged("settings.reset_done");
            return;

        case Action::Close:
            SetVisible(false);
            return;
    }
}

void SettingsPanel::NotifySettingsChanged(const char* status_text) {
    RefreshFromSettings();
    ApplyAuraPreferences(core::ResolveAuraSettings(settings_manager_.Settings(), workspace_manager_
        ? workspace_manager_->FindWorkspace(workspace_manager_->ActiveWorkspaceId()) : nullptr));
    SetStatus(status_text);
    if (on_settings_changed_) {
        on_settings_changed_(settings_manager_.Settings());
    }
    if (panel_) {
        panel_->Layout();
    }
}

void SettingsPanel::SetStatus(const char* text) {
    if (status_label_) {
        status_label_->SetText(text ? Translate(SettingsLocale(settings_manager_.Settings()), text) : "");
    }
}

}  // namespace openbrowser::desktop
