#include "core/capabilities/capability_policy.h"
#include "core/workspaces/workspace.h"

#include "core/storage/atomic_file_store.h"
#include "core/storage/json_helper.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <array>
#include <utility>

namespace openbrowser::core {
namespace {

std::optional<std::string> NormalizeHost(std::string_view host) {
    if (host.empty() || host.size() > 253) return std::nullopt;
    if (host.front() == '[' && host.back() == ']') {
        auto address = host.substr(1, host.size() - 2);
        const auto compressed = address.find("::");
        if (compressed != std::string_view::npos && address.find("::", compressed + 2) != std::string_view::npos)
            return std::nullopt;
        std::array<unsigned, 8> groups{};
        std::size_t count = 0, split = 0;
        for (std::size_t i = 0; i < address.size();) {
            if (i == compressed) { split = count; i += 2; continue; }
            const auto end = address.find(':', i);
            const auto stop = end == std::string_view::npos ? address.size() : end;
            if (stop == i || stop - i > 4 || count == groups.size()) return std::nullopt;
            unsigned group = 0;
            const auto parsed = std::from_chars(address.data() + i, address.data() + stop, group, 16);
            if (parsed.ec != std::errc{} || parsed.ptr != address.data() + stop) return std::nullopt;
            groups[count++] = group;
            if (end == std::string_view::npos) break;
            // Leave the first colon of a compressed sequence for the next iteration.
            i = end == compressed ? end : end + 1;
            if (i == address.size()) return std::nullopt;
        }
        if (compressed == std::string_view::npos) {
            if (count != 8) return std::nullopt;
        } else {
            if (count >= 8) return std::nullopt;
            for (std::size_t i = count; i > split; --i) groups[i - 1 + (8 - count)] = groups[i - 1];
            std::fill(groups.begin() + static_cast<std::ptrdiff_t>(split),
                      groups.begin() + static_cast<std::ptrdiff_t>(split + 8 - count), 0U);
        }
        std::string result = "[";
        for (std::size_t i = 0; i < groups.size(); ++i) {
            if (i) result += ':';
            std::array<char, 4> buffer{};
            const auto encoded = std::to_chars(buffer.data(), buffer.data() + buffer.size(), groups[i], 16);
            result.append(buffer.data(), encoded.ptr);
        }
        return result + ']';
    }
    std::string result;
    std::size_t label_start = 0;
    for (std::size_t i = 0; i <= host.size(); ++i) {
        if (i == host.size() || host[i] == '.') {
            const auto length = i - label_start;
            if (!length || length > 63 || host[label_start] == '-' || host[i - 1] == '-') return std::nullopt;
            label_start = i + 1;
            if (i < host.size()) result += '.';
        } else {
            const char c = host[i];
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-'))
                return std::nullopt;
            result += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }
    const auto dot = result.rfind('.');
    const auto last = std::string_view(result).substr(dot == std::string::npos ? 0 : dot + 1);
    const bool decimal = std::all_of(last.begin(), last.end(), [](char c) { return c >= '0' && c <= '9'; });
    const bool hex = last.starts_with("0x") && last.size() > 2 &&
        std::all_of(last.begin() + 2, last.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
    if (decimal || hex) {
        if (std::count(result.begin(), result.end(), '.') != 3) return std::nullopt;
        for (std::size_t start = 0; start < result.size();) {
            const auto end = result.find('.', start);
            const auto stop = end == std::string::npos ? result.size() : end;
            unsigned value = 0;
            const auto parsed = std::from_chars(result.data() + start, result.data() + stop, value);
            if (parsed.ec != std::errc{} || parsed.ptr != result.data() + stop || value > 255 ||
                (stop - start > 1 && result[start] == '0')) return std::nullopt;
            if (end == std::string::npos) break;
            start = end + 1;
        }
    }
    return result;
}

constexpr std::string_view CapabilityKey(const Capability capability) noexcept {
    switch (capability) {
        case Capability::PageNetwork: return "PageNetwork";
        case Capability::UpdateCheck: return "UpdateCheck";
        case Capability::FilterUpdate: return "FilterUpdate";
        case Capability::Sync: return "Sync";
        case Capability::Dns: return "Dns";
        case Capability::Torrent: return "Torrent";
        case Capability::CrashReport: return "CrashReport";
        case Capability::ExternalService: return "ExternalService";
        case Capability::Camera: return "Camera";
        case Capability::Microphone: return "Microphone";
        case Capability::Geolocation: return "Geolocation";
        case Capability::Notifications: return "Notifications";
        case Capability::ClipboardRead: return "ClipboardRead";
        case Capability::ClipboardWrite: return "ClipboardWrite";
        case Capability::PersistentStorage: return "PersistentStorage";
        case Capability::ThirdPartyStorage: return "ThirdPartyStorage";
        case Capability::Automation: return "Automation";
        case Capability::UserScript: return "UserScript";
    }
    return "Unknown";
}

std::optional<Capability> CapabilityFromKey(const std::string_view key) {
    if (key == "PageNetwork") return Capability::PageNetwork;
    if (key == "UpdateCheck") return Capability::UpdateCheck;
    if (key == "FilterUpdate") return Capability::FilterUpdate;
    if (key == "Sync") return Capability::Sync;
    if (key == "Dns") return Capability::Dns;
    if (key == "Torrent") return Capability::Torrent;
    if (key == "CrashReport") return Capability::CrashReport;
    if (key == "ExternalService") return Capability::ExternalService;
    if (key == "Camera") return Capability::Camera;
    if (key == "Microphone") return Capability::Microphone;
    if (key == "Geolocation") return Capability::Geolocation;
    if (key == "Notifications") return Capability::Notifications;
    if (key == "ClipboardRead") return Capability::ClipboardRead;
    if (key == "ClipboardWrite") return Capability::ClipboardWrite;
    if (key == "PersistentStorage") return Capability::PersistentStorage;
    if (key == "ThirdPartyStorage") return Capability::ThirdPartyStorage;
    if (key == "Automation") return Capability::Automation;
    if (key == "UserScript") return Capability::UserScript;
    return std::nullopt;
}

constexpr std::string_view DecisionKey(const CapabilityDecision decision) noexcept {
    switch (decision) {
        case CapabilityDecision::Allow: return "Allow";
        case CapabilityDecision::Deny: return "Deny";
        case CapabilityDecision::Ask: return "Ask";
    }
    return "Deny";
}

std::optional<CapabilityDecision> DecisionFromKey(const std::string_view key) {
    if (key == "Allow") return CapabilityDecision::Allow;
    if (key == "Deny") return CapabilityDecision::Deny;
    if (key == "Ask") return CapabilityDecision::Ask;
    return std::nullopt;
}

bool ValidateOriginRulesDocument(const std::string_view content) {
    const auto root = storage::ParseJson(content);
    if (!root.has_value() || root->type != storage::JsonValue::Type::Object ||
        root->GetSizeT("schema_version", 0) != 1) {
        return false;
    }

    const auto* origins = root->Find("origin_rules");
    if (origins == nullptr || origins->type != storage::JsonValue::Type::Array) {
        return false;
    }

    for (const auto& origin_item : origins->arr_val) {
        if (origin_item.type != storage::JsonValue::Type::Object ||
            !CapabilityPolicy::ExtractOrigin(origin_item.GetString("origin")) ||
            !IsValidWorkspaceId(origin_item.GetString("workspace_id", "default"))) {
            return false;
        }
        const auto* rules = origin_item.Find("rules");
        if (rules == nullptr || rules->type != storage::JsonValue::Type::Array) {
            return false;
        }
        for (const auto& rule : rules->arr_val) {
            if (rule.type != storage::JsonValue::Type::Object ||
                !CapabilityFromKey(rule.GetString("capability")).has_value() ||
                !DecisionFromKey(rule.GetString("decision")).has_value()) {
                return false;
            }
        }
    }
    return true;
}

}  // namespace

CapabilityPolicy CapabilityPolicy::CreateDefault() {
    CapabilityPolicy policy;
    policy.SetGlobal(Capability::PageNetwork, CapabilityDecision::Allow);
    policy.SetGlobal(Capability::UpdateCheck, CapabilityDecision::Allow);
    policy.SetGlobal(Capability::FilterUpdate, CapabilityDecision::Allow);
    policy.SetGlobal(Capability::Dns, CapabilityDecision::Allow);
    policy.SetGlobal(Capability::PersistentStorage, CapabilityDecision::Allow);

    policy.SetGlobal(Capability::ThirdPartyStorage, CapabilityDecision::Deny);
    policy.SetGlobal(Capability::ExternalService, CapabilityDecision::Deny);
    policy.SetGlobal(Capability::Automation, CapabilityDecision::Deny);
    policy.SetGlobal(Capability::Torrent, CapabilityDecision::Deny);
    policy.SetGlobal(Capability::CrashReport, CapabilityDecision::Deny);

    policy.SetGlobal(Capability::Camera, CapabilityDecision::Ask);
    policy.SetGlobal(Capability::Microphone, CapabilityDecision::Ask);
    policy.SetGlobal(Capability::Geolocation, CapabilityDecision::Ask);
    policy.SetGlobal(Capability::Notifications, CapabilityDecision::Ask);
    policy.SetGlobal(Capability::ClipboardRead, CapabilityDecision::Ask);
    policy.SetGlobal(Capability::ClipboardWrite, CapabilityDecision::Ask);

    return policy;
}

std::optional<std::string> CapabilityPolicy::ExtractScheme(const std::string_view url) {
    const auto colon = url.find(':');
    if (colon != std::string_view::npos && colon > 0) {
        std::string scheme(url.substr(0, colon));
        for (std::size_t i = 0; i < scheme.size(); ++i) {
            const char c = scheme[i];
            const bool alpha = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
            if (!alpha && (i == 0 || !((c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.')))
                return std::nullopt;
            scheme[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return scheme;
    }

    return std::nullopt;
}

std::optional<std::string> CapabilityPolicy::ExtractOrigin(const std::string_view url) {
    const auto scheme_end = url.find("://");
    if (scheme_end == std::string_view::npos) return std::nullopt;
    std::string scheme(url.substr(0, scheme_end));
    for (char& c : scheme) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (scheme != "http" && scheme != "https") return std::nullopt;
    const auto start = scheme_end + 3;
    const auto end = url.find_first_of("/?#", start);
    auto authority = url.substr(start, end == std::string_view::npos ? end : end - start);
    if (authority.empty() || authority.find_first_of("@\\% \t\r\n") != std::string_view::npos) return std::nullopt;
    std::string_view host = authority, port;
    if (authority.front() == '[') {
        const auto bracket = authority.find(']');
        if (bracket == std::string_view::npos) return std::nullopt;
        host = authority.substr(0, bracket + 1);
        if (bracket + 1 < authority.size()) {
            if (authority[bracket + 1] != ':') return std::nullopt;
            port = authority.substr(bracket + 2);
            if (port.empty()) return std::nullopt;
        }
    } else if (const auto colon = authority.find(':'); colon != std::string_view::npos) {
        host = authority.substr(0, colon);
        port = authority.substr(colon + 1);
        if (port.empty()) return std::nullopt;
    }
    const auto normalized = NormalizeHost(host);
    if (!normalized) return std::nullopt;
    std::string result = scheme + "://" + *normalized;
    if (!port.empty()) {
        unsigned number = 0;
        const auto parsed = std::from_chars(port.data(), port.data() + port.size(), number);
        if (parsed.ec != std::errc{} || parsed.ptr != port.data() + port.size() || number == 0 || number > 65535)
            return std::nullopt;
        if (!((scheme == "http" && number == 80) || (scheme == "https" && number == 443)))
            result += ':' + std::to_string(number);
    }
    return result;
}

void CapabilityPolicy::SetGlobal(const Capability capability, const CapabilityDecision decision) {
    const std::lock_guard lock(*mutex_);
    global_rules_[capability] = decision;
}

void CapabilityPolicy::SetWorkspace(
    const WorkspaceId& workspace_id,
    const Capability capability,
    const CapabilityDecision decision) {
    const std::lock_guard lock(*mutex_);
    workspace_rules_[workspace_id][capability] = decision;
}

void CapabilityPolicy::SetOrigin(
    const std::string& origin,
    const Capability capability,
    const CapabilityDecision decision) {
    const std::lock_guard lock(*mutex_);
    const auto normalized = ExtractOrigin(origin);
    if (!normalized) return;
    origin_rules_[*normalized][capability] = decision;
    TriggerAutoSave();
}

void CapabilityPolicy::SetSession(
    const std::string& session_id,
    const Capability capability,
    const CapabilityDecision decision) {
    const std::lock_guard lock(*mutex_);
    session_rules_[session_id][capability] = decision;
}

void CapabilityPolicy::SetWorkspaceOrigin(const WorkspaceId& workspace_id, const std::string& origin,
                                          const Capability capability, const CapabilityDecision decision) {
    const std::lock_guard lock(*mutex_);
    const auto normalized = ExtractOrigin(origin);
    if (!IsValidWorkspaceId(workspace_id) || !normalized) return;
    if (workspace_id == "default") { SetOrigin(origin, capability, decision); return; }
    workspace_origin_rules_[workspace_id][*normalized][capability] = decision;
    TriggerAutoSave();
}

std::map<Capability, CapabilityDecision> CapabilityPolicy::GetOriginRules(
    const std::string& origin) const {
    const std::lock_guard lock(*mutex_);
    const auto normalized = ExtractOrigin(origin);
    if (!normalized) return {};
    const auto it = origin_rules_.find(*normalized);
    if (it != origin_rules_.end()) {
        return it->second;
    }
    return {};
}

bool CapabilityPolicy::ClearOriginRules(const std::string& origin) {
    const std::lock_guard lock(*mutex_);
    const auto normalized = ExtractOrigin(origin);
    if (!normalized) return false;
    origin_rules_.erase(*normalized);
    return PersistRuleDeletion();
}

std::map<Capability, CapabilityDecision> CapabilityPolicy::GetWorkspaceOriginRules(
    const WorkspaceId& workspace_id, const std::string& origin) const {
    const std::lock_guard lock(*mutex_);
    if (workspace_id.empty() || workspace_id == "default") return GetOriginRules(origin);
    const auto normalized = ExtractOrigin(origin);
    if (!normalized) return {};
    const auto scope = workspace_origin_rules_.find(workspace_id);
    if (scope == workspace_origin_rules_.end()) return {};
    const auto rule = scope->second.find(*normalized);
    return rule == scope->second.end() ? RuleSet{} : rule->second;
}

bool CapabilityPolicy::ClearWorkspaceOriginRules(const WorkspaceId& workspace_id, const std::string& origin) {
    const std::lock_guard lock(*mutex_);
    if (workspace_id.empty() || workspace_id == "default") return ClearOriginRules(origin);
    const auto normalized = ExtractOrigin(origin);
    if (!normalized) return false;
    const auto scope = workspace_origin_rules_.find(workspace_id);
    if (scope != workspace_origin_rules_.end() && scope->second.erase(*normalized)) {
        if (scope->second.empty()) workspace_origin_rules_.erase(scope);
    }
    return PersistRuleDeletion();
}

std::map<std::string, std::map<Capability, CapabilityDecision>> CapabilityPolicy::ListWorkspaceOriginRules(
    const WorkspaceId& workspace_id) const {
    const std::lock_guard lock(*mutex_);
    if (workspace_id.empty() || workspace_id == "default") return origin_rules_;
    const auto scope = workspace_origin_rules_.find(workspace_id);
    return scope == workspace_origin_rules_.end() ? decltype(origin_rules_){} : scope->second;
}

bool CapabilityPolicy::PersistRuleDeletion() const {
    if (auto_save_path_.empty()) return true;
    if (!SaveOriginRulesToFile(auto_save_path_, false)) return false;
    const auto backup = std::filesystem::path(auto_save_path_.string() + ".bak");
    std::error_code error;
    std::filesystem::remove(backup, error);
    return !error;
}

void CapabilityPolicy::SetAutoSavePath(std::filesystem::path path) {
    const std::lock_guard lock(*mutex_);
    auto_save_path_ = std::move(path);
}

const std::filesystem::path& CapabilityPolicy::AutoSavePath() const noexcept {
    return auto_save_path_;
}

void CapabilityPolicy::TriggerAutoSave() const {
    if (!auto_save_path_.empty()) {
        static_cast<void>(SaveOriginRulesToFile(auto_save_path_));
    }
}

bool CapabilityPolicy::SaveOriginRulesToFile(const std::filesystem::path& path, const bool keep_backup) const {
    const std::lock_guard lock(*mutex_);
    if (path.empty()) {
        return false;
    }

    std::string out;
    out += "{\n  \"schema_version\": 1,\n  \"origin_rules\": [\n";
    struct ScopedRules { std::string workspace; const std::string* origin; const RuleSet* rules; };
    std::vector<ScopedRules> scopes;
    for (const auto& [origin, rules] : origin_rules_) scopes.push_back({"default", &origin, &rules});
    for (const auto& [workspace, origins] : workspace_origin_rules_)
        for (const auto& [origin, rules] : origins) scopes.push_back({workspace, &origin, &rules});
    std::size_t origin_index = 0;
    for (const auto& scope : scopes) {
        const auto& origin = *scope.origin;
        const auto& rules = *scope.rules;
        out += "    {\n      \"origin\": ";
        storage::EscapeJsonString(origin, out);
        out += ",\n      \"workspace_id\": ";
        storage::EscapeJsonString(scope.workspace, out);
        out += ",\n      \"rules\": [\n";

        std::size_t rule_index = 0;
        for (const auto& [capability, decision] : rules) {
            out += "        {\"capability\": ";
            storage::EscapeJsonString(CapabilityKey(capability), out);
            out += ", \"decision\": ";
            storage::EscapeJsonString(DecisionKey(decision), out);
            out += "}";
            if (++rule_index < rules.size()) {
                out += ",";
            }
            out += "\n";
        }

        out += "      ]\n    }";
        if (++origin_index < scopes.size()) {
            out += ",";
        }
        out += "\n";
    }
    out += "  ]\n}\n";

    return storage::AtomicWriteFile(path, out, keep_backup).success;
}

bool CapabilityPolicy::LoadOriginRulesFromFile(const std::filesystem::path& path) {
    const std::lock_guard lock(*mutex_);
    if (path.empty()) {
        return false;
    }

    const auto result = storage::ReadFileWithBackupRecovery(path, ValidateOriginRulesDocument);
    if (!result.success) {
        return false;
    }

    const auto root = storage::ParseJson(result.content);
    if (!root.has_value()) {
        return false;
    }

    std::map<std::string, RuleSet> loaded;
    std::map<WorkspaceId, std::map<std::string, RuleSet>> workspace_loaded;
    const auto* origins = root->Find("origin_rules");
    for (const auto& origin_item : origins->arr_val) {
        const auto origin = *ExtractOrigin(origin_item.GetString("origin"));
        RuleSet rules;
        const auto* rule_array = origin_item.Find("rules");
        for (const auto& rule : rule_array->arr_val) {
            const auto capability = CapabilityFromKey(rule.GetString("capability"));
            const auto decision = DecisionFromKey(rule.GetString("decision"));
            if (capability.has_value() && decision.has_value()) {
                rules[*capability] = *decision;
            }
        }
        const auto workspace = origin_item.GetString("workspace_id", "default");
        if (workspace.empty() || workspace == "default") loaded[origin] = std::move(rules);
        else workspace_loaded[workspace][origin] = std::move(rules);
    }

    origin_rules_ = std::move(loaded);
    workspace_origin_rules_ = std::move(workspace_loaded);
    return true;
}

CapabilityDecision CapabilityPolicy::Resolve(
    const Capability capability,
    const CapabilityContext& context) const {
    const std::lock_guard lock(*mutex_);
    if (context.session_id.has_value()) {
        const auto scope = session_rules_.find(*context.session_id);
        if (scope != session_rules_.end()) {
            if (const auto decision = FindDecision(scope->second, capability); decision.has_value()) {
                return *decision;
            }
        }
    }

    // Legacy network rules remain global, including in private sessions.
    // Remembered site permissions remain confined to their workspace.
    if (capability == Capability::PageNetwork && context.origin) {
        if (const auto origin = ExtractOrigin(*context.origin)) {
            const auto scope = origin_rules_.find(*origin);
            if (scope != origin_rules_.end()) {
                if (const auto decision = FindDecision(scope->second, capability)) return *decision;
            }
        }
    }
    const auto normalized_origin = !context.private_session && context.origin ? ExtractOrigin(*context.origin) : std::nullopt;
    if (normalized_origin) {
        if (context.workspace_id && !context.workspace_id->empty() && *context.workspace_id != "default") {
            const auto workspace = workspace_origin_rules_.find(*context.workspace_id);
            if (workspace != workspace_origin_rules_.end()) {
                const auto scope = workspace->second.find(*normalized_origin);
                if (scope != workspace->second.end()) {
                    if (const auto decision = FindDecision(scope->second, capability)) return *decision;
                }
            }
        } else {
            const auto scope = origin_rules_.find(*normalized_origin);
            if (scope != origin_rules_.end()) {
                if (const auto decision = FindDecision(scope->second, capability)) return *decision;
            }
        }
    }

    if (!context.private_session && context.workspace_id.has_value()) {
        const auto scope = workspace_rules_.find(*context.workspace_id);
        if (scope != workspace_rules_.end()) {
            if (const auto decision = FindDecision(scope->second, capability); decision.has_value()) {
                return *decision;
            }
        }
    }

    if (const auto decision = FindDecision(global_rules_, capability); decision.has_value()) {
        return *decision;
    }

    return CapabilityDecision::Deny;
}

bool CapabilityPolicy::CanNavigate(
    const std::string& url,
    const CapabilityContext& context) const {
    if (url.empty()) {
        return false;
    }

    const auto scheme = ExtractScheme(url);
    if (!scheme.has_value()) {
        return false;
    }

    if (*scheme == "javascript" || *scheme == "vbscript") {
        return false;
    }

    if (*scheme == "about") {
        return true;
    }
    if ((*scheme == "http" || *scheme == "https") && !ExtractOrigin(url)) return false;

    CapabilityContext effective_context = context;
    if (!effective_context.origin.has_value()) {
        effective_context.origin = ExtractOrigin(url);
    }

    const auto decision = Resolve(Capability::PageNetwork, effective_context);
    return decision == CapabilityDecision::Allow;
}

bool CapabilityPolicy::CanLoadResource(
    const std::string& url,
    const std::string& initiator,
    const CapabilityContext& context) const {
    (void)initiator;

    if (url.empty()) {
        return false;
    }

    const auto scheme = ExtractScheme(url);
    if (!scheme.has_value()) {
        return false;
    }

    if (*scheme == "javascript" || *scheme == "vbscript") {
        return false;
    }

    if (*scheme == "data" || *scheme == "blob" || *scheme == "about") {
        return true;
    }
    if ((*scheme == "http" || *scheme == "https") && !ExtractOrigin(url)) return false;

    CapabilityContext effective_context = context;
    const auto resource_origin = ExtractOrigin(url);
    if (resource_origin.has_value()) {
        effective_context.origin = resource_origin;
    }

    const auto decision = Resolve(Capability::PageNetwork, effective_context);
    return decision == CapabilityDecision::Allow;
}

std::optional<CapabilityDecision> CapabilityPolicy::FindDecision(
    const RuleSet& rules,
    const Capability capability) {
    const auto it = rules.find(capability);
    return it == rules.end() ? std::nullopt : std::optional<CapabilityDecision>{it->second};
}

}  // namespace openbrowser::core
