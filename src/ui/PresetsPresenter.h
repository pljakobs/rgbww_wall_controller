#pragma once

#include "ui/UiStateStore.h"
#include "ui/screens/PresetsScreen.h"

namespace lightinator::ui {

class PresetsPresenter {
public:
    explicit PresetsPresenter(UiStateStore& state);

    void bind(screens::PresetsScreen* screen);
    void unbind();
    void onSelectionChanged();
    void onPresetsChanged();
    void onSyncStateChanged();
    void onControllersChanged();

private:
    void pushContext();
    void pushPresets();
    void pushSyncState();

    UiStateStore& state_;
    screens::PresetsScreen* screen_ = nullptr;
};

} // namespace lightinator::ui