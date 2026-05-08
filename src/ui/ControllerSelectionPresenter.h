#pragma once

#include "ui/UiStateStore.h"
#include "ui/screens/ControllerSelectionScreen.h"

namespace lightinator::ui {

class ControllerSelectionPresenter {
public:
    explicit ControllerSelectionPresenter(UiStateStore& state);

    void bind(screens::ControllerSelectionScreen* screen);
    void unbind();
    void onControllersChanged();
    void onSelectionChanged();
    void onSyncStateChanged();

private:
    void pushControllers();
    void pushSyncState();

    UiStateStore& state_;
    screens::ControllerSelectionScreen* screen_ = nullptr;
};

} // namespace lightinator::ui