#include "ui/WallPanelShell.h"

namespace lightinator::ui {

WallPanelShell::TouchTarget WallPanelShell::targetAt(int16_t x, int16_t y) const
{
    if (x >= kBurgerLeft && x <= kBurgerRight &&
        y >= kBurgerTop && y <= kBurgerBottom) {
        return TouchTarget::Burger;
    }

    if (!menuOpen_ || y < kHeaderHeight) {
        return TouchTarget::None;
    }

    if (x >= kMenuRowX && x < kMenuRowX + kMenuRowWidth) {
        if (y >= kMenuRowTop && y < kMenuRowTop + kMenuRowHeight) {
            return TouchTarget::Favorites;
        }
        if (y >= kMenuRowTop + kMenuRowStep &&
            y < kMenuRowTop + kMenuRowStep + kMenuRowHeight) {
            return TouchTarget::Lights;
        }
    }

    if (x >= kMenuWidth) {
        return TouchTarget::OutsideMenu;
    }
    return TouchTarget::None;
}

bool WallPanelShell::updateTouch(bool pressed, int16_t x, int16_t y)
{
    if (pressed && !touched_) {
        touchedTarget_ = targetAt(x, y);
    }

    if (!pressed && touched_) {
        const TouchTarget releasedTarget = targetAt(x, y);
        const bool completedTap = touchedTarget_ != TouchTarget::None &&
            releasedTarget == touchedTarget_;
        bool changed = false;

        if (completedTap) {
            switch (touchedTarget_) {
            case TouchTarget::Burger:
                menuOpen_ = !menuOpen_;
                changed = true;
                break;
            case TouchTarget::Favorites:
                menuOpen_ = false;
                activeTab_ = ShellTab::Favorites;
                changed = true;
                break;
            case TouchTarget::Lights:
                menuOpen_ = false;
                activeTab_ = ShellTab::Lights;
                changed = true;
                break;
            case TouchTarget::OutsideMenu:
                menuOpen_ = false;
                changed = true;
                break;
            case TouchTarget::None:
                break;
            }
        }

        touchedTarget_ = TouchTarget::None;
        touched_ = false;
        return changed;
    }

    touched_ = pressed;
    return false;
}

} // namespace lightinator::ui
