#include "core/capabilities/capability_policy.h"
#include "core/focus_queue/focus_queue.h"
#include "core/session/browser_session.h"
#include "core/session/session_persistence.h"
#include "core/workspaces/workspace_manager.h"
#include "core/settings/aura_preferences.h"
#include "core/settings/privacy_diagnostics.h"
#include "core/settings/settings_manager.h"
#include "fakes/fake_browser_engine.h"

#include <iostream>
#include <string>
#include <vector>

namespace {

int failures = 0;

void Require(const bool condition, const std::string& message) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

void TestWorkspaceManagerDefaultsAndListing() {
    openbrowser::core::WorkspaceManager manager;

    Require(manager.HasWorkspace("default"), "Default workspace should exist");
    Require(manager.HasWorkspace("work"), "Work workspace should exist");
    Require(manager.HasWorkspace("personal"), "Personal workspace should exist");

    const auto* def = manager.FindWorkspace("default");
    Require(def != nullptr, "FindWorkspace(default) should return workspace");
    Require(def->name == "Default", "Default workspace name should match");
    Require(def->icon == "⌂", "Default workspace should have Aura home glyph");
    Require(!def->is_ephemeral, "Default workspace should not be ephemeral");

    const auto* work = manager.FindWorkspace("work");
    Require(work != nullptr && work->icon == "◆", "Work workspace should have Aura work glyph");
    const auto* personal = manager.FindWorkspace("personal");
    Require(personal != nullptr && personal->icon == "○", "Personal workspace should have Aura personal glyph");

    const auto& default_ref = manager.DefaultWorkspace();
    Require(default_ref.id == "default", "DefaultWorkspace() id should be default");

    const auto list = manager.ListWorkspaces();
    Require(list.size() == 3, "Initial list should contain 3 workspaces");
    Require(list.size() >= 3 && list[0].id == "default" && list[1].id == "work" && list[2].id == "personal",
            "Aura workspace list should keep default, work, personal visual order");
}

void TestWorkspaceCreationAndRemoval() {
    openbrowser::core::WorkspaceManager manager;

    const bool created = manager.CreateWorkspace({
        .id = "finance",
        .name = "Finance & Banking",
        .badge_color = "#EAB308",
        .is_ephemeral = false,
        .icon = "¤",
    });
    Require(created, "Creating new workspace finance should succeed");
    Require(manager.HasWorkspace("finance"), "HasWorkspace(finance) should be true");
    const auto* finance = manager.FindWorkspace("finance");
    Require(finance != nullptr && finance->icon == "¤", "Custom workspace glyph should be retained");

    const bool duplicate = manager.CreateWorkspace({
        .id = "finance",
        .name = "Duplicate",
        .badge_color = "#FFFFFF",
        .is_ephemeral = false,
    });
    Require(!duplicate, "Creating duplicate workspace should fail");

    const bool remove_default = manager.RemoveWorkspace("default");
    Require(!remove_default, "Removing default workspace should be disallowed");

    const bool removed_finance = manager.RemoveWorkspace("finance");
    Require(removed_finance, "Removing custom workspace should succeed");
    Require(!manager.HasWorkspace("finance"), "HasWorkspace(finance) should now be false");
}

void TestVisualWorkspacePersistenceAndLegacyFallback() {
    using namespace openbrowser::core;

    WorkspaceManager manager;
    Require(manager.CreateWorkspace({
        .id = "research",
        .name = "Research",
        .badge_color = "#F97316",
        .is_ephemeral = false,
        .icon = "◇",
    }), "Created visual research workspace");
    Require(manager.SetActiveWorkspace("research"), "Activated visual research workspace");

    const auto serialized = manager.Serialize();
    WorkspaceManager round_trip;
    Require(round_trip.Deserialize(serialized), "Visual workspace document round-tripped");
    const auto* research = round_trip.FindWorkspace("research");
    Require(research != nullptr, "Research workspace survived round-trip");
    Require(research != nullptr && research->badge_color == "#F97316", "Workspace color survived round-trip");
    Require(research != nullptr && research->icon == "◇", "Workspace glyph survived round-trip");
    Require(round_trip.ActiveWorkspaceId() == "research", "Visual active workspace survived round-trip");

    const std::string legacy_json =
        "{\"schema_version\":1,\"active_workspace_id\":\"work\",\"workspaces\":["
        "{\"id\":\"default\",\"name\":\"Default\",\"badge_color\":\"#3B82F6\",\"is_ephemeral\":false},"
        "{\"id\":\"work\",\"name\":\"Work\",\"badge_color\":\"#10B981\",\"is_ephemeral\":false},"
        "{\"id\":\"custom\",\"name\":\"Custom\",\"badge_color\":\"#64748B\",\"is_ephemeral\":false}]}";
    WorkspaceManager legacy;
    Require(legacy.Deserialize(legacy_json), "Pre-Aura workspace document remains readable");
    const auto* legacy_default = legacy.FindWorkspace("default");
    const auto* legacy_work = legacy.FindWorkspace("work");
    const auto* legacy_custom = legacy.FindWorkspace("custom");
    Require(legacy_default != nullptr && legacy_default->icon == "⌂", "Legacy default receives home glyph");
    Require(legacy_work != nullptr && legacy_work->icon == "◆", "Legacy work receives work glyph");
    Require(legacy_custom != nullptr && legacy_custom->icon == "◇", "Legacy custom workspace receives neutral glyph");
}

void TestActiveWorkspaceAndCycling() {
    openbrowser::core::WorkspaceManager manager;

    Require(manager.ActiveWorkspaceId() == "default", "Initial active workspace should be default");

    const auto next1 = manager.CycleNextWorkspace();
    Require(next1 == "work", "CycleNextWorkspace should follow Aura visual order");
    Require(manager.ActiveWorkspaceId() == next1, "Active workspace should update on cycle");

    const bool set_personal = manager.SetActiveWorkspace("personal");
    Require(set_personal, "SetActiveWorkspace(personal) should succeed");
    Require(manager.ActiveWorkspaceId() == "personal", "Active workspace should now be personal");

    const bool remove_active = manager.RemoveWorkspace("personal");
    Require(!remove_active, "Removing currently active workspace should fail");

    const bool set_invalid = manager.SetActiveWorkspace("nonexistent");
    Require(!set_invalid, "SetActiveWorkspace on unknown id should fail");
}

void TestBrowserSessionWithWorkspaces() {
    openbrowser::tests::FakeBrowserEngine engine;
    openbrowser::core::BrowserSession session(engine);

    openbrowser::core::Tab tab1;
    tab1.id = "tab-work";
    tab1.url = "https://work.internal";
    tab1.title = "Internal Portal";
    tab1.lifecycle = openbrowser::core::TabLifecycle::Active;
    tab1.workspace_id = "work";

    openbrowser::core::Tab tab2;
    tab2.id = "tab-personal";
    tab2.url = "https://social.example";
    tab2.title = "Social";
    tab2.lifecycle = openbrowser::core::TabLifecycle::Background;
    tab2.workspace_id = "personal";

    openbrowser::core::Tab tab3;
    tab3.id = "tab-default";
    tab3.url = "https://docs.example";
    tab3.title = "Docs";
    tab3.lifecycle = openbrowser::core::TabLifecycle::Background;
    tab3.workspace_id = std::nullopt;

    Require(session.OpenTab(std::move(tab1), true), "Opening work tab should succeed");
    Require(session.OpenTab(std::move(tab2), false), "Opening personal tab should succeed");
    Require(session.OpenTab(std::move(tab3), false), "Opening default tab should succeed");

    std::vector<openbrowser::tests::EngineCommand> create_commands;
    for (const auto& cmd : engine.commands) {
        if (cmd.type == openbrowser::tests::EngineCommandType::Create) {
            create_commands.push_back(cmd);
        }
    }

    Require(create_commands.size() == 3, "Engine should receive 3 create commands");
    Require(create_commands[0].workspace_id.has_value() && *create_commands[0].workspace_id == "work",
            "Command 0 should have work workspace");
    Require(create_commands[1].workspace_id.has_value() && *create_commands[1].workspace_id == "personal",
            "Command 1 should have personal workspace");
    Require(!create_commands[2].workspace_id.has_value(),
            "Command 2 should have nullopt workspace");

    const auto* found_work = session.FindTab("tab-work");
    Require(found_work != nullptr && found_work->workspace_id == "work",
            "Session should preserve tab-work workspace");
}

void TestCapabilityPolicyWorkspaceRules() {
    using namespace openbrowser::core;

    auto policy = CapabilityPolicy::CreateDefault();
    policy.SetGlobal(Capability::Geolocation, CapabilityDecision::Deny);
    policy.SetWorkspace("work", Capability::Geolocation, CapabilityDecision::Allow);

    CapabilityContext work_ctx;
    work_ctx.workspace_id = "work";
    work_ctx.origin = "https://internal.corp";

    CapabilityContext personal_ctx;
    personal_ctx.workspace_id = "personal";
    personal_ctx.origin = "https://random.site";

    Require(policy.Resolve(Capability::Geolocation, work_ctx) == CapabilityDecision::Allow,
            "Workspace rule should override global rule to Allow for work workspace");
    Require(policy.Resolve(Capability::Geolocation, personal_ctx) == CapabilityDecision::Deny,
            "Personal workspace without rule should fallback to global Deny");
}

void TestSessionPersistenceWorkspaceRoundTrip() {
    using namespace openbrowser::core;

    openbrowser::tests::FakeBrowserEngine engine;
    BrowserSession session(engine);
    FocusQueue queue;

    Tab t1;
    t1.id = "t1";
    t1.url = "https://work.slack.com";
    t1.title = "Slack";
    t1.lifecycle = TabLifecycle::Active;
    t1.workspace_id = "work";

    Tab t2;
    t2.id = "t2";
    t2.url = "https://youtube.com";
    t2.title = "YouTube";
    t2.lifecycle = TabLifecycle::Background;
    t2.workspace_id = "personal";

    Require(session.OpenTab(std::move(t1), true), "OpenTab t1 should succeed");
    Require(session.OpenTab(std::move(t2), false), "OpenTab t2 should succeed");

    const auto snapshot = SessionPersistence::CaptureSnapshot(session, queue, true);
    const auto serialized = SessionPersistence::Serialize(snapshot);
    const auto parsed = SessionPersistence::Deserialize(serialized);

    Require(parsed.has_value(), "Snapshot deserialization should succeed");
    Require(parsed->tabs.size() == 2, "Snapshot should contain 2 tabs");
    Require(parsed->tabs[0].workspace_id == "work", "First tab workspace should be work");
    Require(parsed->tabs[1].workspace_id == "personal", "Second tab workspace should be personal");

    openbrowser::tests::FakeBrowserEngine engine2;
    BrowserSession restored_session(engine2);
    FocusQueue restored_queue;
    const bool restored = SessionPersistence::RestoreSession(restored_session, restored_queue, *parsed);
    Require(restored, "Restoring session should succeed");

    const auto* restored_t1 = restored_session.FindTab("t1");
    Require(restored_t1 != nullptr && restored_t1->workspace_id == "work",
            "Restored t1 workspace should be work");
    const auto* restored_t2 = restored_session.FindTab("t2");
    Require(restored_t2 != nullptr && restored_t2->workspace_id == "personal",
            "Restored t2 workspace should be personal");
}

}  // namespace

void TestWorkspaceAuraPreferences() {
    using namespace openbrowser::core;
    WorkspaceManager workspaces;
    Require(workspaces.SetAuraThemePack("work", "calm"), "Set work theme pack");
    Require(!workspaces.SetAuraThemePack("work", "unknown"), "Reject unknown pack");
    Require(!workspaces.SetAuraThemePack("missing", "focus"), "Reject unknown workspace");
    Require(!workspaces.CreateWorkspace({.id = "../escape", .name = "Unsafe"}), "Reject path traversal workspace");
    Require(!IsValidWorkspaceId("Work") && !IsValidWorkspaceId("con"), "Reject filesystem aliases");
    WorkspaceManager restored;
    Require(restored.Deserialize(workspaces.Serialize()), "Workspace pack round trip");
    BrowserSettings global;
    global.history_recording_enabled = false;
    global.search_provider_name = "private-marker";
    const auto calm = ResolveAuraSettings(global, restored.FindWorkspace("work"));
    Require(calm.appearance_theme == "light" && calm.aura_sidebar_state == "expanded" && calm.new_tab_wallpaper == "soft",
        "Workspace pack controls appearance");
    Require(!calm.history_recording_enabled, "Pack cannot override privacy settings");
    Require(ResolveAuraSettings(global, restored.FindWorkspace("personal")).appearance_theme == global.appearance_theme,
        "Other workspaces inherit global appearance");
    SettingsManager settings;
    global.history_retention_days = 30;
    settings.UpdateSettings(global);
    SettingsManager reloaded;
    Require(reloaded.Deserialize(settings.Serialize()) && !reloaded.Settings().history_recording_enabled &&
        reloaded.Settings().history_retention_days == 30, "Privacy settings round trip");
    const auto summary = BuildPrivacyDiagnostic(global, 3, 10, 2);
    Require(summary.find("http") == std::string::npos && summary.find("private-marker") == std::string::npos,
        "Diagnostic contains no site or workspace identifiers");
}

int main() {
    TestWorkspaceAuraPreferences();
    TestWorkspaceManagerDefaultsAndListing();
    TestWorkspaceCreationAndRemoval();
    TestVisualWorkspacePersistenceAndLegacyFallback();
    TestActiveWorkspaceAndCycling();
    TestBrowserSessionWithWorkspaces();
    TestCapabilityPolicyWorkspaceRules();
    TestSessionPersistenceWorkspaceRoundTrip();

    if (failures != 0) {
        std::cerr << "workspace_tests failed with " << failures << " failures.\n";
        return 1;
    }

    std::cout << "All workspace tests passed!\n";
    return 0;
}
