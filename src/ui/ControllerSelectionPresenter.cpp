#include "ui/ControllerSelectionPresenter.h"

namespace lightinator::ui {

ControllerSelectionPresenter::ControllerSelectionPresenter(UiStateStore& state)
    : state_(state)
{
}

void ControllerSelectionPresenter::bind(screens::ControllerSelectionScreen* screen)
{
    screen_ = screen;
    if (screen_ != nullptr) {
        pushControllers();
        pushSyncState();
    }
}

void ControllerSelectionPresenter::unbind()
{
    screen_ = nullptr;
}

void ControllerSelectionPresenter::onControllersChanged()
{
    if (screen_ != nullptr) {
        pushControllers();
    }
}

void ControllerSelectionPresenter::onSelectionChanged()
{
    if (screen_ != nullptr) {
        pushControllers();
    }
}

void ControllerSelectionPresenter::onSyncStateChanged()
{
    if (screen_ != nullptr) {
        pushSyncState();
    }
}

void ControllerSelectionPresenter::pushControllers()
{
    std::vector<screens::ControllerSelectionScreen::ControllerRow> rows;
    rows.reserve(state_.controllers().size());
    for (const auto& controller : state_.controllers()) {
        screens::ControllerSelectionScreen::ControllerRow row;
        row.id = controller.id;
        row.name = controller.name;
        row.ip = controller.ip;
        row.online = controller.online;
        row.selected = controller.id == state_.selectedControllerId();
        rows.push_back(std::move(row));
    }
    screen_->setControllers(rows);
}

void ControllerSelectionPresenter::pushSyncState()
{
    screen_->setSyncState(state_.syncInProgress(), state_.lastSyncError());
}

} // namespace lightinator::ui