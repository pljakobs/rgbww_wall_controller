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
    static constexpr int16_t kHeaderHeight = 72;
    static constexpr int16_t kTabHeight = 64;

    ShellTab activeTab() const
    {
        return activeTab_;
    }

    bool updateTouch(bool pressed, int16_t x, int16_t y);

private:
    ShellTab tabAt(int16_t x, int16_t y) const;

    ShellTab activeTab_ = ShellTab::Favorites;
    bool touched_ = false;
    ShellTab touchedTab_ = ShellTab::Favorites;
    bool touchedAValidTab_ = false;
};

} // namespace lightinator::ui
