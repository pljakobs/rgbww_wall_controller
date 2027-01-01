#pragma once

namespace lightinator::ui {

class WakeTouchGuard {
public:
    void suppressUntilRelease()
    {
        suppressing_ = true;
    }

    bool isSuppressing() const
    {
        return suppressing_;
    }

    bool accept(bool pressed)
    {
        if (!suppressing_) {
            return pressed;
        }
        if (!pressed) {
            suppressing_ = false;
        }
        return false;
    }

private:
    bool suppressing_ = false;
};

} // namespace lightinator::ui
