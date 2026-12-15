#pragma once

#include "internal_pages.h"

#include "core/capabilities/capability_policy.h"
#include "core/capabilities/permission_request.h"
#include "core/workspaces/workspace.h"
#include "devtools/network/network_observation_sink.h"
#include "engine/browser_engine.h"

#include "include/cef_base.h"
#include "include/cef_browser.h"
#include "include/cef_client.h"
#include "include/cef_permission_handler.h"
#include "include/cef_request_context.h"
#include "include/views/cef_browser_view.h"
#include "include/views/cef_panel.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>

namespace openbrowser::core {
class ContentFilter;
class TransferBroker;
class CompatibilityMitigationRegistry;
class UserAgentPolicyEngine;
class FilterDecisionLog;
}

namespace openbrowser::devtools::network {
class ConnectionRegistry;
}

namespace openbrowser::desktop {

class CefBrowserEngine final : public engine::BrowserEngine, public CefBaseRefCounted {
public:
    using FindResultCallback = std::function<void(
        const core::TabId&,
        int match_count,
        int active_match_ordinal,
        bool final_update)>;

    explicit CefBrowserEngine(CefRefPtr<CefPanel> browser_host);

    CefBrowserEngine(const CefBrowserEngine&) = delete;
    CefBrowserEngine& operator=(const CefBrowserEngine&) = delete;

    [[nodiscard]] static CefBrowserEngine* ActiveInstance() noexcept {
        return ActiveInstanceSlot();
    }

    void SetEventSink(engine::BrowserEngineEventSink* sink) noexcept override;
    void CreateTab(const core::Tab& tab) override;
    void CloseTab(const core::TabId& tab_id) override;
    void ActivateTab(const core::TabId& tab_id) override;
    void Navigate(const engine::NavigationRequest& request) override;
    void GoBack(const core::TabId& tab_id) override;
    void GoForward(const core::TabId& tab_id) override;
    void Reload(const core::TabId& tab_id) override;
    void Suspend(const core::TabId& tab_id) override;
    void Resume(const core::TabId& tab_id) override;

    void FindInPage(
        const core::TabId& tab_id,
        const std::string& text,
        bool forward,
        bool find_next);
    void StopFinding(const core::TabId& tab_id, bool clear_selection = true);
    void SetFindResultCallback(FindResultCallback callback);

    [[nodiscard]] int ZoomPercent(const core::TabId& tab_id);
    int ZoomIn(const core::TabId& tab_id);
    int ZoomOut(const core::TabId& tab_id);
    int ResetZoom(const core::TabId& tab_id);

    void SetStorageRoot(std::filesystem::path root);
    [[nodiscard]] const std::filesystem::path& StorageRoot() const noexcept;
    void SetNewTabAppearance(const NewTabAppearance& appearance) {
        internal_pages_.SetNewTabAppearance(appearance);
    }

    void SetEphemeralMode(bool enabled) noexcept override;
    [[nodiscard]] bool IsEphemeralMode() const noexcept override;
    void PurgeEphemeralContext() override;
    [[nodiscard]] CefRefPtr<CefRequestContext> GetOrCreateRequestContext(
        const std::optional<core::WorkspaceId>& workspace_id,
        bool is_ephemeral = false);

    void SetNetworkObservationSink(devtools::network::NetworkObservationSink* sink) noexcept;
    [[nodiscard]] bool NetworkObservationEnabled() const noexcept;

    void SetCapabilityPolicy(core::CapabilityPolicy* policy) noexcept;
    [[nodiscard]] const core::CapabilityPolicy* Policy() const noexcept;
    [[nodiscard]] core::CapabilityPolicy* MutablePolicy() const noexcept;

    void SetTransferBroker(core::TransferBroker* broker) noexcept;
    [[nodiscard]] core::TransferBroker* TransferBroker() const noexcept;

    void SetContentFilter(core::ContentFilter* filter) noexcept;
    [[nodiscard]] core::ContentFilter* ContentFilter() const noexcept;

    void SetConnectionRegistry(devtools::network::ConnectionRegistry* registry) noexcept;
    [[nodiscard]] devtools::network::ConnectionRegistry* ConnectionRegistry() const noexcept;

    void SetUserAgentPolicyEngine(core::UserAgentPolicyEngine* ua_engine) noexcept;
    [[nodiscard]] const core::UserAgentPolicyEngine* UserAgentEngine() const noexcept;

    void SetMitigationRegistry(core::CompatibilityMitigationRegistry* mitigations) noexcept;
    [[nodiscard]] const core::CompatibilityMitigationRegistry* MitigationRegistry() const noexcept;

    void SetDecisionLog(core::FilterDecisionLog* log) noexcept;
    [[nodiscard]] core::FilterDecisionLog* DecisionLog() const noexcept;

    void AddPermissionPromptObserver(core::PermissionPromptObserver* observer);
    void RemovePermissionPromptObserver(core::PermissionPromptObserver* observer) noexcept;

    void RegisterPermissionPrompt(
        uint64_t prompt_id,
        core::TabId tab_id,
        std::string origin,
        std::vector<core::Capability> capabilities,
        CefRefPtr<CefPermissionPromptCallback> callback);

    void RegisterMediaAccessPrompt(
        core::TabId tab_id,
        std::string origin,
        uint32_t requested_permissions,
        std::vector<core::Capability> capabilities,
        CefRefPtr<CefMediaAccessCallback> callback);

    void DismissPermissionPrompt(uint64_t prompt_id);

    void RespondToPermission(
        uint64_t prompt_id,
        core::PermissionResponse response,
        bool remember_for_origin);

    [[nodiscard]] std::optional<core::PermissionPrompt> FindPromptForTab(const core::TabId& tab_id) const;
    [[nodiscard]] std::optional<core::CapabilityContext> PermissionContextForTab(
        const core::TabId& tab_id, const std::string& origin) const;

    void NotifyBrowserCreated(const core::TabId& tab_id, CefRefPtr<CefBrowser> browser);
    void NotifyBrowserBeforeClose(const core::TabId& tab_id);
    void NotifyNavigationStarted(const core::TabId& tab_id, std::string url);
    void NotifyNavigationCommitted(const core::TabId& tab_id, std::string url);
    void NotifyPermissionFrameNavigation(const core::TabId& tab_id);
    void NotifyNavigationFailed(
        const core::TabId& tab_id,
        std::string url,
        int error_code,
        std::string error_text);
    void NotifyTitleChanged(const core::TabId& tab_id, std::string title);
    void NotifyRendererCrashed(const core::TabId& tab_id, std::string reason);
    void NotifyFindResult(
        const core::TabId& tab_id,
        int match_count,
        int active_match_ordinal,
        bool final_update);

    // May be called from CEF's IO thread. Delivery to the Network Lab sink is
    // always serialized onto the CEF UI thread.
    void PostNetworkEvent(devtools::network::NetworkEvent event);
    void DeliverNetworkEventOnUi(devtools::network::NetworkEvent event);

    // A browser tab closes inside the shared top-level window. CEF's
    // default DoClose behavior forwards a close notification to that parent
    // window; suppress it unless a real window shutdown is already underway.
    [[nodiscard]] bool ShouldSuppressTopLevelCloseForTab() const;

    void BeginWindowClose();
    [[nodiscard]] bool CanCloseWindow();
    void NotifyWindowDestroyed();

    void SetActionDispatcher(std::function<void(const std::string&)> dispatcher);
    void PostAction(const std::string& action_id);

private:
    class ActiveInstanceRegistration final {
    public:
        explicit ActiveInstanceRegistration(CefBrowserEngine* owner) noexcept
            : owner_(owner) {
            ActiveInstanceSlot() = owner_;
        }

        ~ActiveInstanceRegistration() {
            if (ActiveInstanceSlot() == owner_) {
                ActiveInstanceSlot() = nullptr;
            }
        }

        ActiveInstanceRegistration(const ActiveInstanceRegistration&) = delete;
        ActiveInstanceRegistration& operator=(const ActiveInstanceRegistration&) = delete;

    private:
        CefBrowserEngine* owner_;
    };

    [[nodiscard]] static CefBrowserEngine*& ActiveInstanceSlot() noexcept {
        static CefBrowserEngine* instance = nullptr;
        return instance;
    }

    struct Surface {
        CefRefPtr<CefBrowserView> view;
        CefRefPtr<CefClient> client;
        std::optional<std::string> queued_navigation;
        bool browser_created{false};
        bool closing{false};
        core::WorkspaceId workspace_id{"default"};
        bool is_ephemeral{false};
        std::uint64_t document_generation{0};
    };

    using SurfaceMap = std::unordered_map<core::TabId, Surface>;

    [[nodiscard]] SurfaceMap::iterator FindSurface(const core::TabId& tab_id);
    [[nodiscard]] SurfaceMap::const_iterator FindSurface(const core::TabId& tab_id) const;
    [[nodiscard]] CefRefPtr<CefBrowser> BrowserForCommand(const core::TabId& tab_id);
    void HideActiveSurface();
    [[nodiscard]] std::optional<std::uint64_t> CurrentPermissionDocumentGeneration(
        const core::TabId& tab_id, const std::string& origin) const;
    void CancelPermissionPrompt(uint64_t prompt_id);
    void InvalidatePermissionPrompts(const core::TabId& tab_id);
    void MaybeQuitAfterClose();

    struct PendingPrompt {
        core::PermissionPrompt info;
        std::uint64_t document_generation{0};
        CefRefPtr<CefPermissionPromptCallback> permission_callback;
        CefRefPtr<CefMediaAccessCallback> media_callback;
        uint32_t requested_media_permissions{0};
    };

    ActiveInstanceRegistration active_instance_registration_{this};
    InternalPageRegistry internal_pages_;
    CefRefPtr<CefPanel> browser_host_;
    SurfaceMap surfaces_;
    std::optional<core::TabId> active_tab_id_;
    engine::BrowserEngineEventSink* event_sink_{nullptr};
    std::atomic<devtools::network::NetworkObservationSink*> network_sink_{nullptr};
    std::atomic<core::CapabilityPolicy*> capability_policy_{nullptr};
    std::atomic<core::TransferBroker*> transfer_broker_{nullptr};
    std::atomic<core::ContentFilter*> content_filter_{nullptr};
    std::unordered_map<uint64_t, PendingPrompt> pending_prompts_;
    std::vector<core::PermissionPromptObserver*> prompt_observers_;
    uint64_t next_media_prompt_id_{0x8000000000000000ULL};
    std::size_t live_browser_count_{0};
    bool window_close_requested_{false};
    bool window_destroyed_{false};
    bool message_loop_quit_requested_{false};

    std::filesystem::path storage_root_;
    std::unordered_map<core::WorkspaceId, CefRefPtr<CefRequestContext>> workspace_contexts_;
    std::atomic<bool> is_ephemeral_mode_{false};
    CefRefPtr<CefRequestContext> ephemeral_context_;
    std::atomic<devtools::network::ConnectionRegistry*> connection_registry_{nullptr};
    std::atomic<core::UserAgentPolicyEngine*> ua_engine_{nullptr};
    std::atomic<core::CompatibilityMitigationRegistry*> mitigation_registry_{nullptr};
    std::atomic<core::FilterDecisionLog*> filter_decision_log_{nullptr};
    std::function<void(const std::string&)> action_dispatcher_;
    FindResultCallback find_result_callback_;

    IMPLEMENT_REFCOUNTING(CefBrowserEngine);
};

}  // namespace openbrowser::desktop
