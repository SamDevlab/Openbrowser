#include "../apps/desktop/auxiliary_localization.h"

#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {

void Require(const bool condition, const std::string_view message) {
    if (!condition) {
        std::cerr << "Assertion failed: " << message << '\n';
        std::exit(1);
    }
}

}  // namespace

int main() {
    using namespace openbrowser;
    using core::localization::Locale;
    using desktop::AuxiliaryCapability;
    using desktop::AuxiliaryCategory;
    using desktop::AuxiliaryPermissionPrompt;
    using desktop::LocalizeAction;

    core::ActionDefinition action{.id = "navigation.new_tab", .title = "New Tab", .description = "Open a new browser tab"};
    const auto translated = LocalizeAction(Locale::PtBr, action);
    Require(translated.id == action.id && translated.title == "Nova aba", "action identity and title");
    Require(translated.description == "Abrir uma nova aba do navegador", "action description");
    action.id = "external.action";
    Require(LocalizeAction(Locale::PtBr, action).title == action.title, "unknown actions retain their title");
    Require(AuxiliaryCategory(Locale::PtBr, core::ActionCategory::Privacy) == "Privacidade", "category");
    Require(AuxiliaryCapability(Locale::PtBr, core::Capability::Camera) == "C\u00e2mera", "capability");

    core::PermissionPrompt prompt{
        .origin = "https://example.test/{capabilities}",
        .capabilities = {core::Capability::Camera, core::Capability::Microphone}};
    Require(AuxiliaryPermissionPrompt(Locale::PtBr, true, prompt) ==
                "Permiss\u00e3o privada: https://example.test/{capabilities} quer acessar: C\u00e2mera, Microfone",
            "private prompt preserves the origin and translates capabilities");
    Require(AuxiliaryPermissionPrompt(Locale::EnUs, false, prompt) ==
                "https://example.test/{capabilities} wants access to: Camera, Microphone",
            "English prompt preserves the origin");
    std::cout << "Auxiliary localization tests passed.\n";
    return 0;
}
