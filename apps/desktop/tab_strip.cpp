#include "tab_strip.h"

#include "aura_accessibility.h"
#include "aura_motion.h"
#include "chrome_localization.h"
#include "core/navigation/internal_urls.h"
#include "core/profiles/profile_manager.h"
#include "core/session/browser_session.h"
#include "core/session/session_privacy_orchestrator.h"
#include "core/workspaces/workspace_manager.h"
#include "icon_system.h"

#include "include/cef_task.h"
#include "include/views/cef_box_layout.h"
#include "include/views/cef_button_delegate.h"
#include "include/views/cef_label_button.h"
#include "include/views/cef_panel.h"
#include "include/views/cef_window.h"
#include "include/wrapper/cef_helpers.h"

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace openbrowser::desktop {
namespace {

class DeferredUiTask final : public CefTask {
public:
    explicit DeferredUiTask(std::function<void()> callback)
        : callback_(std::move(callback)) {}

    void Execute() override {
        CEF_REQUIRE_UI_THREAD();
        if (callback_) {
            callback_();
            callback_ = nullptr;
        }
    }

private:
    std::function<void()> callback_;

    IMPLEMENT_REFCOUNTING(DeferredUiTask);
};

}  // namespace

class TabStrip::TabActionDelegate final : public CefButtonDelegate {
public:
    TabActionDelegate(TabStrip& tab_strip, const TabAction action, std::string tab_id)
        : tab_strip_(tab_strip), action_(action), tab_id_(std::move(tab_id)) {}

    void OnButtonPressed(CefRefPtr<CefButton> /*button*/) override {
        CEF_REQUIRE_UI_THREAD();

        // BrowserSession mutations synchronously notify TabStrip and can call
        // RebuildTabs(), which removes the current button/delegate tree. Queue
        // the domain action to the next UI turn so the native press callback
        // completes before any view-tree rebuild is allowed to happen.
        TabStrip* tab_strip = &tab_strip_;
        std::weak_ptr<bool> alive_token = tab_strip_.alive_token_;
        const TabAction action = action_;
        const std::string tab_id = tab_id_;
        CefPostTask(
            TID_UI,
            new DeferredUiTask([tab_strip, alive_token, action, tab_id]() {
                const auto alive = alive_token.lock();
                if (alive && *alive && tab_strip != nullptr) {
                    tab_strip->HandleTabAction(action, tab_id);
                }
            }));
    }

private:
    TabStrip& tab_strip_;
    TabAction action_;
    std::string tab_id_;

    IMPLEMENT_REFCOUNTING(TabActionDelegate);
};

TabStrip::TabStrip(
    core::BrowserSession& session,
    core::WorkspaceManager* workspace_manager,
    core::ProfileManager* profile_manager,
    core::SessionPrivacyOrchestrator* privacy_orchestrator)
    : session_(session),
      workspace_manager_(workspace_manager),
      profile_manager_(profile_manager),
      privacy_orchestrator_(privacy_orchestrator) {
    session_.AddObserver(this);

    panel_ = CefPanel::CreatePanel(nullptr);

    CefBoxLayoutSettings settings{};
    settings.horizontal = 1;
    settings.between_child_spacing = 4;
    settings.inside_border_horizontal_spacing = 10;
    settings.inside_border_vertical_spacing = 5;
    settings.cross_axis_alignment = CEF_AXIS_ALIGNMENT_CENTER;
    layout_ = panel_->SetToBoxLayout(settings);

    // WorkspacesManager is restored before BrowserSession. Honor its persisted
    // active workspace even if the session snapshot happened to restore a tab
    // from another workspace as the active surface.
    if (workspace_manager_ != nullptr) {
        static_cast<void>(ActivateOrCreateTabForActiveWorkspace());
    }
    RebuildTabs();
}

TabStrip::~TabStrip() {
    *alive_token_ = false;
    session_.RemoveObserver(this);
}

void TabStrip::SetLocale(const core::localization::Locale locale) {
    CEF_REQUIRE_UI_THREAD();
    if (locale_ == locale) return;
    locale_ = locale;
    RebuildTabs();
}

CefRefPtr<CefPanel> TabStrip::View() const noexcept {
    return panel_;
}

bool TabStrip::CycleWorkspace() {
    CEF_REQUIRE_UI_THREAD();
    if (workspace_manager_ == nullptr) {
        return false;
    }

    static_cast<void>(workspace_manager_->CycleNextWorkspace());
    const bool activated = ActivateOrCreateTabForActiveWorkspace();
    RebuildTabs();
    return activated;
}

bool TabStrip::SelectWorkspace(const std::string& workspace_id) {
    CEF_REQUIRE_UI_THREAD();
    if (workspace_manager_ == nullptr || workspace_id.empty()) {
        return false;
    }

    if (workspace_id != workspace_manager_->ActiveWorkspaceId() &&
        !workspace_manager_->SetActiveWorkspace(workspace_id)) {
        return false;
    }

    const bool activated = ActivateOrCreateTabForActiveWorkspace();
    RebuildTabs();
    return activated;
}

void TabStrip::OnBrowserSessionChanged(const core::BrowserSession& /*session*/) {
    CEF_REQUIRE_UI_THREAD();

    // Programmatic activation (for example a Focus Queue item) may intentionally
    // jump to a tab in another workspace. Make that jump explicit at the
    // workspace layer so the tab strip and CEF surface remain consistent.
    SyncWorkspaceToActiveTab();
    RebuildTabs();
}

bool TabStrip::IsTabInActiveWorkspace(const core::Tab& tab) const {
    if (workspace_manager_ == nullptr) {
        return true;
    }

    const std::string tab_workspace =
        (tab.workspace_id.has_value() && !tab.workspace_id->empty()) ? *tab.workspace_id : "default";
    return tab_workspace == workspace_manager_->ActiveWorkspaceId();
}

bool TabStrip::IsTabVisibleInCurrentContext(const core::Tab& tab) const {
    if (!IsTabInActiveWorkspace(tab)) {
        return false;
    }

    if (privacy_orchestrator_ != nullptr) {
        return privacy_orchestrator_->IsTabVisible(tab);
    }

    if (profile_manager_ != nullptr) {
        const auto active = profile_manager_->GetActiveProfile();
        const bool is_profile_ephemeral = active != nullptr && active->IsEphemeral();
        if (is_profile_ephemeral != tab.is_ephemeral) {
            return false;
        }
    }

    return true;
}

void TabStrip::SyncWorkspaceToActiveTab() {
    if (workspace_manager_ == nullptr || !session_.ActiveTabId().has_value()) {
        return;
    }

    const auto* active_tab = session_.FindTab(*session_.ActiveTabId());
    if (active_tab == nullptr) {
        return;
    }

    // Never allow a persistent tab activation to redefine workspace state while
    // Private Mode is active. SessionPrivacyOrchestrator is still the authority.
    if (privacy_orchestrator_ != nullptr && !privacy_orchestrator_->IsTabVisible(*active_tab)) {
        static_cast<void>(ActivateOrCreateTabForActiveWorkspace());
        return;
    }

    const std::string tab_workspace =
        (active_tab->workspace_id.has_value() && !active_tab->workspace_id->empty())
            ? *active_tab->workspace_id
            : "default";

    if (tab_workspace != workspace_manager_->ActiveWorkspaceId() &&
        workspace_manager_->HasWorkspace(tab_workspace)) {
        static_cast<void>(workspace_manager_->SetActiveWorkspace(tab_workspace));
    }
}

bool TabStrip::OpenNewTabForActiveWorkspace() {
    std::string new_id = "tab-" + std::to_string(++next_tab_index_);
    while (session_.FindTab(new_id) != nullptr) {
        new_id = "tab-" + std::to_string(++next_tab_index_);
    }

    std::optional<core::WorkspaceId> ws_id = std::nullopt;
    if (workspace_manager_ != nullptr) {
        ws_id = workspace_manager_->ActiveWorkspaceId();
    }

    const bool is_ephemeral = (privacy_orchestrator_ != nullptr)
        ? privacy_orchestrator_->IsPrivateModeActive()
        : (profile_manager_ != nullptr &&
           profile_manager_->GetActiveProfile() != nullptr &&
           profile_manager_->GetActiveProfile()->IsEphemeral());

    core::Tab new_tab;
    new_tab.id = new_id;
    new_tab.url = is_ephemeral
        ? std::string(core::navigation::kPrivateNewTabUrl)
        : std::string(core::navigation::kNewTabUrl);
    new_tab.title = is_ephemeral ? "Private Tab" : "New Tab";
    new_tab.lifecycle = core::TabLifecycle::Active;
    new_tab.workspace_id = ws_id;
    new_tab.is_ephemeral = is_ephemeral;
    return session_.OpenTab(std::move(new_tab), true);
}

bool TabStrip::ActivateOrCreateTabForActiveWorkspace() {
    for (const auto& tab : session_.Tabs()) {
        if (!IsTabVisibleInCurrentContext(tab)) {
            continue;
        }

        if (privacy_orchestrator_ != nullptr) {
            return privacy_orchestrator_->ActivateTab(tab.id);
        }
        return session_.ActivateTab(tab.id);
    }

    return OpenNewTabForActiveWorkspace();
}

void TabStrip::HandleTabAction(const TabAction action, const std::string& tab_id) {
    CEF_REQUIRE_UI_THREAD();

    switch (action) {
        case TabAction::Activate:
            if (!tab_id.empty()) {
                const auto* tab = session_.FindTab(tab_id);
                if (tab == nullptr || !IsTabVisibleInCurrentContext(*tab)) {
                    break;
                }
                if (privacy_orchestrator_ != nullptr) {
                    static_cast<void>(privacy_orchestrator_->ActivateTab(tab_id));
                } else {
                    static_cast<void>(session_.ActivateTab(tab_id));
                }
            }
            break;
        case TabAction::Close:
            if (!tab_id.empty()) {
                if (privacy_orchestrator_ != nullptr) {
                    static_cast<void>(privacy_orchestrator_->CloseTab(tab_id));
                } else {
                    static_cast<void>(session_.CloseTab(tab_id));
                }
            }
            break;
        case TabAction::NewTab:
            static_cast<void>(OpenNewTabForActiveWorkspace());
            break;
    }
}

void TabStrip::RebuildTabs() {
    CEF_REQUIRE_UI_THREAD();

    panel_->RemoveAllChildViews();
    delegates_.clear();

    const auto& tabs = session_.Tabs();
    const auto& active_id = session_.ActiveTabId();

    for (const auto& tab : tabs) {
        if (!IsTabVisibleInCurrentContext(tab)) {
            continue;
        }

        const bool is_active = active_id.has_value() && *active_id == tab.id;
        const bool is_discarded = tab.lifecycle == core::TabLifecycle::Discarded;
        std::string title_text = tab.title.empty() ? tab.url : tab.title;
        if (core::navigation::IsNewTabUrl(tab.url)) {
            title_text = ChromeText(locale_, "newtab.title");
        } else if (tab.is_ephemeral && tab.url == core::navigation::kPrivateNewTabUrl) {
            title_text = ChromeText(locale_, "chrome.tab.private");
        }

        std::string status_suffix;
        if (is_active) {
            status_suffix += " (" + ChromeText(locale_, "chrome.tab.status.active") + ")";
        }
        if (is_discarded) {
            status_suffix += " (" + ChromeText(locale_, "chrome.tab.status.sleeping") + ")";
        }
        if (tab.navigation_state == core::NavigationState::Loading) {
            status_suffix += " (" + ChromeText(locale_, "chrome.tab.status.loading") + ")";
        } else if (tab.navigation_state == core::NavigationState::Failed) {
            status_suffix += " (" + ChromeText(locale_, "chrome.tab.status.failed") + ")";
        }

        std::string label = title_text + status_suffix;
        if (label.size() > 28) {
            label = label.substr(0, 25) + "...";
        }

        std::string accessible_name = title_text;
        if (is_active) {
            accessible_name = ChromeTitleText(locale_, "chrome.tab.active", accessible_name);
        }
        if (is_discarded) {
            accessible_name = ChromeTitleText(locale_, "chrome.tab.sleeping", accessible_name);
        }
        if (tab.navigation_state == core::NavigationState::Loading) {
            accessible_name = ChromeTitleText(locale_, "chrome.tab.loading", accessible_name);
        } else if (tab.navigation_state == core::NavigationState::Failed) {
            accessible_name = ChromeTitleText(locale_, "chrome.tab.failed", accessible_name);
        }

        auto activate_delegate = CefRefPtr<CefButtonDelegate>(
            new TabActionDelegate(*this, TabAction::Activate, tab.id));
        delegates_.push_back(activate_delegate);
        auto tab_btn = CefLabelButton::CreateLabelButton(activate_delegate, label);
        aura::EnableButtonMotion(tab_btn);
        aura::ConfigureActionButton(
            tab_btn,
            accessible_name,
            is_active ? ChromeTitleText(locale_, "chrome.tab.active", title_text) : title_text,
            aura::kTabAccessibilityGroupId);
        panel_->AddChildView(tab_btn);
        layout_->SetFlexForView(tab_btn, 0);

        // Keep the strip visually calm: only the active tab exposes a dedicated
        // close control. Ctrl+W remains available for every tab.
        if (is_active) {
            auto close_delegate = CefRefPtr<CefButtonDelegate>(
                new TabActionDelegate(*this, TabAction::Close, tab.id));
            delegates_.push_back(close_delegate);
            auto close_btn = CefLabelButton::CreateLabelButton(close_delegate, "");
            ConfigureIconButton(
                close_btn,
                IconId::Close,
                "",
                ChromeTitleText(locale_, "chrome.tab.close", title_text),
                ChromeText(locale_, "chrome.tab.close_tip"),
                aura::kTabAccessibilityGroupId);
            aura::EnableButtonMotion(close_btn);
            aura::ConfigureActionButton(
                close_btn,
                ChromeTitleText(locale_, "chrome.tab.close", title_text),
                ChromeText(locale_, "chrome.tab.close_tip"),
                aura::kTabAccessibilityGroupId);
            panel_->AddChildView(close_btn);
            layout_->SetFlexForView(close_btn, 0);
        }
    }

    auto new_tab_delegate = CefRefPtr<CefButtonDelegate>(
        new TabActionDelegate(*this, TabAction::NewTab, ""));
    delegates_.push_back(new_tab_delegate);
    auto new_tab_btn = CefLabelButton::CreateLabelButton(new_tab_delegate, "");
    ConfigureIconButton(
        new_tab_btn,
        IconId::Add,
        "",
        ChromeText(locale_, "chrome.tab.new"),
        ChromeText(locale_, "chrome.tab.new_tip"),
        aura::kTabAccessibilityGroupId);
    aura::EnableButtonMotion(new_tab_btn);
    aura::ConfigureActionButton(
        new_tab_btn,
        ChromeText(locale_, "chrome.tab.new"),
        ChromeText(locale_, "chrome.tab.new_tip"),
        aura::kTabAccessibilityGroupId);
    panel_->AddChildView(new_tab_btn);
    layout_->SetFlexForView(new_tab_btn, 0);

    panel_->Layout();
    auto window = panel_->GetWindow();
    if (window) {
        window->Layout();
    }
}

}  // namespace openbrowser::desktop
