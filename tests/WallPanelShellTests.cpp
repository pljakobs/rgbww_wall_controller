#include <cassert>

#include "RenderPassLoop.h"
#include "WakeTouchGuard.h"
#include "ui/WallPanelShell.h"

namespace {

void favoritesStartAtHome()
{
    lightinator::ui::WallPanelShell shell;
    assert(shell.activeTab() == lightinator::ui::ShellTab::Favorites);
}

void lightsAreReachableByACompleteTap()
{
    lightinator::ui::WallPanelShell shell;
    shell.updateTouch(true, 360, 72);
    assert(shell.activeTab() == lightinator::ui::ShellTab::Favorites);
    assert(shell.updateTouch(false, 360, 72));
    assert(shell.activeTab() == lightinator::ui::ShellTab::Lights);
}

void aDragThroughATabDoesNotNavigate()
{
    lightinator::ui::WallPanelShell shell;
    shell.updateTouch(true, 360, 72);
    assert(!shell.updateTouch(false, 100, 300));
    assert(shell.activeTab() == lightinator::ui::ShellTab::Favorites);
}

void renderPassesContinueUntilComplete()
{
    int remainingPasses = 3;
    const bool complete = lightinator::ui::finishRenderPasses(
        [&] { return remainingPasses > 0; },
        [&] {
            --remainingPasses;
            return remainingPasses == 0;
        },
        8);
    assert(complete);
    assert(remainingPasses == 0);
}

void stalledRenderingIsReportedAsFailure()
{
    const bool complete = lightinator::ui::finishRenderPasses(
        [] { return true; },
        [] { return false; },
        3);
    assert(!complete);
}

void wakingTouchIsConsumedUntilRelease()
{
    lightinator::ui::WakeTouchGuard guard;
    guard.suppressUntilRelease();

    assert(!guard.accept(true));
    assert(!guard.accept(true));
    assert(!guard.accept(false));
    assert(guard.accept(true));
}

} // namespace

int main()
{
    favoritesStartAtHome();
    lightsAreReachableByACompleteTap();
    aDragThroughATabDoesNotNavigate();
    renderPassesContinueUntilComplete();
    stalledRenderingIsReportedAsFailure();
    wakingTouchIsConsumedUntilRelease();
    return 0;
}
