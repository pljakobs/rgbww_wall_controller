#include "ui/PresetsPresenter.h"

namespace lightinator::ui {

PresetsPresenter::PresetsPresenter(UiStateStore& state)
    : state_(state)
{
}

void PresetsPresenter::bind(screens::PresetsScreen* screen)
{
    screen_ = screen;
    if (screen_ != nullptr) {
        pushContext();
        pushPresets();
        pushSyncState();
    }
}

void PresetsPresenter::unbind()
{
    screen_ = nullptr;
}

void PresetsPresenter::onSelectionChanged()
{
    if (screen_ != nullptr) {
        pushContext();
    }
}

void PresetsPresenter::onPresetsChanged()
{
    if (screen_ != nullptr) {
        pushPresets();
    }
}

void PresetsPresenter::onSyncStateChanged()
{
    if (screen_ != nullptr) {
        pushSyncState();
    }
}

void PresetsPresenter::onControllersChanged()
{
    if (screen_ != nullptr) {
        pushContext();
    }
}

void PresetsPresenter::pushContext()
{
    String controllerName;
    for (const auto& controller : state_.controllers()) {
        if (controller.id == state_.selectedControllerId()) {
            controllerName = controller.name;
            break;
        }
    }
    screen_->setSelectedControllerName(controllerName);
}

void PresetsPresenter::pushPresets()
{
    screen_->setPresets(state_.presets());
}

void PresetsPresenter::pushSyncState()
{
    screen_->setSyncState(state_.syncInProgress(), state_.lastSyncError());
}

} // namespace lightinator::ui