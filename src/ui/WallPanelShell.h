#pragma once

#include <cstdint>

namespace lightinator::ui {

enum class ShellTab {
    Favorites,
    Lights,
};

class WallPanelShell {
public:
    static constexpr uint16_t kWidth = 480;
    static constexpr uint16_t kHeight = 480;
    static constexpr int16_t kHeaderHeight = 64;
    static constexpr int16_t kBurgerLeft = 8;
    static constexpr int16_t kBurgerTop = 10;
    static constexpr int16_t kBurgerRight = 54;
    static constexpr int16_t kBurgerBottom = 50;
    static constexpr int16_t kMenuWidth = 190;
    static constexpr int16_t kMenuRowX = 10;
    static constexpr int16_t kMenuRowWidth = 168;
    static constexpr int16_t kMenuRowHeight = 38;
    static constexpr int16_t kMenuRowTop = 82;
    static constexpr int16_t kMenuRowStep = 48;

    ShellTab activeTab() const
    {
        return activeTab_;
    }

    bool menuOpen() const
    {
        return menuOpen_;
    }

    bool updateTouch(bool pressed, int16_t x, int16_t y);

private:
    enum class TouchTarget {
        None,
        Burger,
        Favorites,
        Lights,
        OutsideMenu,
    };

    TouchTarget targetAt(int16_t x, int16_t y) const;

    ShellTab activeTab_ = ShellTab::Favorites;
    bool touched_ = false;
    bool menuOpen_ = false;
    TouchTarget touchedTarget_ = TouchTarget::None;
};

} // namespace lightinator::ui
