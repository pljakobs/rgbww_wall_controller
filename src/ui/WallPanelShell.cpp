#include "ui/WallPanelShell.h"

namespace lightinator::ui {

ShellTab WallPanelShell::tabAt(int16_t x, int16_t y) const
{
    const int16_t tabBottom = kHeaderHeight + kTabHeight;
    if (y < kHeaderHeight || y >= tabBottom || x < 0 || x >= kWidth) {
        return ShellTab::Favorites;
    }
    return (x < static_cast<int16_t>(kWidth / 2)) ? ShellTab::Favorites : ShellTab::Lights;
}

bool WallPanelShell::updateTouch(bool pressed, int16_t x, int16_t y)
{
    if (pressed && !touched_) {
        touchedAValidTab_ =
            y >= kHeaderHeight && y < (kHeaderHeight + kTabHeight) &&
            x >= 0 && x < static_cast<int16_t>(kWidth);
        if (touchedAValidTab_) {
            touchedTab_ = tabAt(x, y);
        }
    }

    if (!pressed && touched_) {
        const bool validRelease = touchedAValidTab_ &&
            y >= kHeaderHeight && y < (kHeaderHeight + kTabHeight) &&
            x >= 0 && x < static_cast<int16_t>(kWidth) &&
            tabAt(x, y) == touchedTab_;
        const bool changed = validRelease && activeTab_ != touchedTab_;
        if (validRelease) {
            activeTab_ = touchedTab_;
        }
        touchedAValidTab_ = false;
        touched_ = false;
        return changed;
    }

    touched_ = pressed;
    return false;
}

} // namespace lightinator::ui
