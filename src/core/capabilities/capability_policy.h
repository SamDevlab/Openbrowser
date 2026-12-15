#pragma once

#include "core/tabs/tab.h"

#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace openbrowser::core {

enum class Capability {
    PageNetwork,
    UpdateCheck,
    FilterUpdate,
    Sync,
    Dns,
    Torrent,
    CrashReport,
    ExternalService,
    Camera,
    Microphone,
    Geolocation,
    Notifications,
    ClipboardRead,
    ClipboardWrite,
    PersistentStorage,
    ThirdPartyStorage,
    Automation,
    UserScript,
};

enum class CapabilityDecision {
    Allow,
    Deny,
    Ask,
};

struct CapabilityContext {
    std::optional<WorkspaceId> workspace_id;
    std::optional<std::string> origin;
    std::optional<std::string> session_id;
    bool private_session{false};
};

class CapabilityPolicy {
public:
    [[nodiscard]] static CapabilityPolicy CreateDefault();
    [[nodiscard]] static std::optional<std::string> ExtractOrigin(std::string_view url);
    [[nodiscard]] static std::optional<std::string> ExtractScheme(std::string_view url);

    void SetGlobal(Capability capability, CapabilityDecision decision);
    void SetWorkspace(const WorkspaceId& workspace_id, Capability capability, CapabilityDecision decision);
    void SetOrigin(const std::string& origin, Capability capability, CapabilityDecision decision);
    void SetWorkspaceOrigin(const WorkspaceId& workspace_id, const std::string& origin,
                            Capability capability, CapabilityDecision decision);
    void SetSession(const std::string& session_id, Capability capability, CapabilityDecision decision);

    [[nodiscard]] std::map<Capability, CapabilityDecision> GetOriginRules(const std::string& origin) const;
    bool ClearOriginRules(const std::string& origin);
    [[nodiscard]] std::map<Capability, CapabilityDecision> GetWorkspaceOriginRules(
        const WorkspaceId& workspace_id, const std::string& origin) const;
    bool ClearWorkspaceOriginRules(const WorkspaceId& workspace_id, const std::string& origin);
    [[nodiscard]] std::map<std::string, std::map<Capability, CapabilityDecision>> ListWorkspaceOriginRules(
        const WorkspaceId& workspace_id) const;

    void SetAutoSavePath(std::filesystem::path path);
    [[nodiscard]] const std::filesystem::path& AutoSavePath() const noexcept;
    [[nodiscard]] bool SaveOriginRulesToFile(const std::filesystem::path& path, bool keep_backup = true) const;
    bool LoadOriginRulesFromFile(const std::filesystem::path& path);

    [[nodiscard]] CapabilityDecision Resolve(Capability capability, const CapabilityContext& context) const;

    [[nodiscard]] bool CanNavigate(const std::string& url, const CapabilityContext& context = {}) const;
    [[nodiscard]] bool CanLoadResource(
        const std::string& url,
        const std::string& initiator = {},
        const CapabilityContext& context = {}) const;

private:
    using RuleSet = std::map<Capability, CapabilityDecision>;

    [[nodiscard]] static std::optional<CapabilityDecision> FindDecision(
        const RuleSet& rules,
        Capability capability);
    void TriggerAutoSave() const;
    [[nodiscard]] bool PersistRuleDeletion() const;

    RuleSet global_rules_;
    std::map<WorkspaceId, RuleSet> workspace_rules_;
    std::map<std::string, RuleSet> origin_rules_;
    std::map<WorkspaceId, std::map<std::string, RuleSet>> workspace_origin_rules_;
    std::map<std::string, RuleSet> session_rules_;
    std::filesystem::path auto_save_path_;
    // CEF evaluates resource policies on its IO thread while UI actions edit rules.
    mutable std::shared_ptr<std::recursive_mutex> mutex_{std::make_shared<std::recursive_mutex>()};
};

}  // namespace openbrowser::core
