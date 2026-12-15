#include "command_palette_overlay.h"
#include "auxiliary_localization.h"

#include <algorithm>
#include <utility>

#include "include/views/cef_box_layout.h"
#include "include/views/cef_label_button.h"
#include "include/views/cef_textfield.h"
#include "include/wrapper/cef_helpers.h"

namespace openbrowser::desktop {

class CommandPaletteOverlay::QueryFieldDelegate final : public CefTextfieldDelegate {
public:
    explicit QueryFieldDelegate(CommandPaletteOverlay& overlay)
        : overlay_(overlay) {}

    void OnAfterUserAction(CefRefPtr<CefTextfield> textfield) override {
        CEF_REQUIRE_UI_THREAD();
        overlay_.SetQuery(textfield->GetText().ToString());
    }

    bool OnKeyEvent(
        CefRefPtr<CefTextfield> /*textfield*/,
        const CefKeyEvent& event) override {
        CEF_REQUIRE_UI_THREAD();
        if (event.type == KEYEVENT_RAWKEYDOWN || event.type == KEYEVENT_KEYDOWN) {
            if (event.windows_key_code == 13) { // Enter key
                overlay_.ExecuteTopResult();
                return true;
            }
            if (event.windows_key_code == 27) { // Escape key
                overlay_.SetVisible(false);
                return true;
            }
        }
        return false;
    }

private:
    CommandPaletteOverlay& overlay_;

    IMPLEMENT_REFCOUNTING(QueryFieldDelegate);
};

class CommandPaletteOverlay::ActionItemDelegate final : public CefButtonDelegate {
public:
    ActionItemDelegate(CommandPaletteOverlay& overlay, std::string action_id)
        : overlay_(overlay), action_id_(std::move(action_id)) {}

    void OnButtonPressed(CefRefPtr<CefButton> /*button*/) override {
        CEF_REQUIRE_UI_THREAD();
        overlay_.ExecuteAction(action_id_);
    }

private:
    CommandPaletteOverlay& overlay_;
    std::string action_id_;

    IMPLEMENT_REFCOUNTING(ActionItemDelegate);
};

CommandPaletteOverlay::CommandPaletteOverlay(
    core::ActionRegistry& action_registry,
    std::function<void(const std::string&)> on_action_executed)
    : action_registry_(action_registry),
      palette_(action_registry),
      on_action_executed_(std::move(on_action_executed)) {

    container_ = CefPanel::CreatePanel(nullptr);

    CefBoxLayoutSettings container_settings{};
    container_settings.horizontal = 0;
    container_settings.between_child_spacing = 4;
    container_settings.inside_border_horizontal_spacing = 12;
    container_settings.inside_border_vertical_spacing = 8;
    container_settings.cross_axis_alignment = CEF_AXIS_ALIGNMENT_STRETCH;
    container_layout_ = container_->SetToBoxLayout(container_settings);

    search_delegate_ = new QueryFieldDelegate(*this);
    search_field_ = CefTextfield::CreateTextfield(search_delegate_);
    search_field_->SetPlaceholderText(AuxiliaryText(locale_, "aux.palette.search"));
    search_field_->SetAccessibleName(AuxiliaryText(locale_, "aux.palette.search"));
    container_->AddChildView(search_field_);

    results_panel_ = CefPanel::CreatePanel(nullptr);
    CefBoxLayoutSettings results_settings{};
    results_settings.horizontal = 0;
    results_settings.between_child_spacing = 2;
    results_settings.cross_axis_alignment = CEF_AXIS_ALIGNMENT_STRETCH;
    results_layout_ = results_panel_->SetToBoxLayout(results_settings);
    container_->AddChildView(results_panel_);

    container_->SetVisible(false);
    RebuildResultsView();
}

CommandPaletteOverlay::~CommandPaletteOverlay() = default;

CefRefPtr<CefPanel> CommandPaletteOverlay::View() const noexcept {
    return container_;
}

void CommandPaletteOverlay::SetVisible(bool visible) {
    container_->SetVisible(visible);
    if (visible) {
        if (search_field_) {
            search_field_->SetText("");
            current_query_.clear();
            search_field_->RequestFocus();
            RebuildResultsView();
        }
    }
}

bool CommandPaletteOverlay::IsVisible() const {
    return container_->IsVisible();
}

void CommandPaletteOverlay::ToggleVisibility() {
    SetVisible(!IsVisible());
}

void CommandPaletteOverlay::SetLocale(const core::localization::Locale locale) {
    CEF_REQUIRE_UI_THREAD();
    if (locale_ == locale) return;
    locale_ = locale;
    if (search_field_) {
        search_field_->SetPlaceholderText(AuxiliaryText(locale_, "aux.palette.search"));
        search_field_->SetAccessibleName(AuxiliaryText(locale_, "aux.palette.search"));
    }
    RebuildResultsView();
}

void CommandPaletteOverlay::SetQuery(const std::string& query) {
    current_query_ = query;
    RebuildResultsView();
}

const std::string& CommandPaletteOverlay::GetQuery() const noexcept {
    return current_query_;
}

void CommandPaletteOverlay::ExecuteTopResult() {
    if (!current_results_.empty()) {
        ExecuteAction(current_results_.front().action.id);
    }
}

void CommandPaletteOverlay::ExecuteAction(const std::string& action_id) {
    SetVisible(false);
    static_cast<void>(action_registry_.ExecuteAction(action_id));
    if (on_action_executed_) {
        on_action_executed_(action_id);
    }
}

void CommandPaletteOverlay::RebuildResultsView() {
    results_panel_->RemoveAllChildViews();
    result_delegates_.clear();

    // Search translated titles and descriptions as well as the canonical action text.
    core::ActionRegistry localized_registry;
    for (auto action : action_registry_.ListActions()) {
        static_cast<void>(localized_registry.RegisterAction(LocalizeAction(locale_, std::move(action))));
    }
    const core::CommandPalette localized_palette(localized_registry);
    current_results_ = localized_palette.Search(current_query_);
    for (auto match : palette_.Search(current_query_)) {
        const auto existing = std::find_if(current_results_.begin(), current_results_.end(),
            [&match](const auto& item) { return item.action.id == match.action.id; });
        if (existing == current_results_.end()) {
            match.action = LocalizeAction(locale_, std::move(match.action));
            current_results_.push_back(std::move(match));
        } else {
            existing->score = std::max(existing->score, match.score);
        }
    }
    std::sort(current_results_.begin(), current_results_.end(), [](const auto& a, const auto& b) {
        if (a.score != b.score) return a.score > b.score;
        if (a.action.title != b.action.title) return a.action.title < b.action.title;
        return a.action.id < b.action.id;
    });
    const std::size_t max_items = std::min<std::size_t>(current_results_.size(), 6);
    for (std::size_t i = 0; i < max_items; ++i) {
        const auto& res = current_results_[i];
        std::string label = "[" + AuxiliaryCategory(locale_, res.action.category) + "] " +
                            res.action.title + " - " + res.action.description;
        if (!res.action.shortcut_hint.empty()) {
            label += " (" + res.action.shortcut_hint + ")";
        }

        auto delegate = new ActionItemDelegate(*this, res.action.id);
        result_delegates_.push_back(delegate);

        auto btn = CefLabelButton::CreateLabelButton(delegate, label);
        btn->SetAccessibleName(label);
        results_panel_->AddChildView(btn);
    }

    results_panel_->InvalidateLayout();
}

} // namespace openbrowser::desktop
