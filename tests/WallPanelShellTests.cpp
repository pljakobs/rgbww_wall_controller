#include <cassert>

#include "RenderPassLoop.h"
#include "ShellFramebuffer.h"
#include "WakeTouchGuard.h"
#include "ui/WallPanelShell.h"

namespace {

void favoritesStartAtHome()
{
    lightinator::ui::WallPanelShell shell;
    assert(shell.activeTab() == lightinator::ui::ShellTab::Favorites);
    assert(!shell.menuOpen());
}

void originalHeaderAndDrawerGeometryIsPreserved()
{
    lightinator::ui::WallPanelShell shell;

    assert(shell.kWidth == 480);
    assert(shell.kHeight == 480);
    assert(lightinator::ui::WallPanelShell::kHeaderHeight == 64);
    assert(lightinator::ui::WallPanelShell::kMenuWidth == 190);
    assert(lightinator::ui::WallPanelShell::kMenuRowX == 10);
    assert(lightinator::ui::WallPanelShell::kMenuRowWidth == 168);
    assert(lightinator::ui::WallPanelShell::kMenuRowHeight == 38);
    assert(lightinator::ui::WallPanelShell::kMenuRowTop == 82);
    assert(lightinator::ui::WallPanelShell::kMenuRowStep == 48);
}

void burgerOpensAndClosesTheOriginalDrawer()
{
    lightinator::ui::WallPanelShell shell;

    shell.updateTouch(true, 20, 20);
    assert(!shell.menuOpen());
    assert(shell.updateTouch(false, 20, 20));
    assert(shell.menuOpen());

    shell.updateTouch(true, 42, 30);
    assert(shell.updateTouch(false, 42, 30));
    assert(!shell.menuOpen());
}

void lightsAreReachableFromTheBurgerMenu()
{
    lightinator::ui::WallPanelShell shell;
    shell.updateTouch(true, 20, 20);
    shell.updateTouch(false, 20, 20);
    assert(shell.menuOpen());

    const int16_t lightsRowY =
        lightinator::ui::WallPanelShell::kMenuRowTop +
        lightinator::ui::WallPanelShell::kMenuRowStep;
    shell.updateTouch(true, 80, lightsRowY + 20);
    assert(shell.activeTab() == lightinator::ui::ShellTab::Favorites);
    assert(shell.updateTouch(false, 80, lightsRowY + 20));
    assert(shell.activeTab() == lightinator::ui::ShellTab::Lights);
    assert(!shell.menuOpen());

    shell.updateTouch(true, 20, 20);
    shell.updateTouch(false, 20, 20);
    shell.updateTouch(true, 80, lightinator::ui::WallPanelShell::kMenuRowTop + 20);
    assert(shell.updateTouch(
        false,
        80,
        lightinator::ui::WallPanelShell::kMenuRowTop + 20));
    assert(shell.activeTab() == lightinator::ui::ShellTab::Favorites);
}

void aDragThroughTheMenuDoesNotNavigate()
{
    lightinator::ui::WallPanelShell shell;
    shell.updateTouch(true, 20, 20);
    shell.updateTouch(false, 20, 20);

    shell.updateTouch(true, 80, 150);
    assert(!shell.updateTouch(false, 80, 300));
    assert(shell.activeTab() == lightinator::ui::ShellTab::Favorites);
    assert(shell.menuOpen());
}

void tappingOutsideTheDrawerDismissesIt()
{
    lightinator::ui::WallPanelShell shell;
    shell.updateTouch(true, 20, 20);
    shell.updateTouch(false, 20, 20);
    assert(shell.menuOpen());

    shell.updateTouch(true, 300, 200);
    assert(shell.updateTouch(false, 300, 200));
    assert(!shell.menuOpen());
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

void fullScreenShellFrameUsesOnlyDriverBackedExternalStorage()
{
    uint16_t driverFramebuffer[lightinator::ui::ShellFramebuffer::kPixelCount] = {};
    lightinator::ui::ShellFramebuffer framebuffer;

    assert(framebuffer.bind(
        driverFramebuffer,
        sizeof(driverFramebuffer),
        lightinator::ui::ShellFramebuffer::Storage::ExternalDriver));
    assert(framebuffer.isBound());
    assert(framebuffer.data() == driverFramebuffer);
    assert(framebuffer.byteCount() == lightinator::ui::ShellFramebuffer::kByteCount);
    assert(lightinator::ui::ShellFramebuffer::kWidth ==
        lightinator::ui::WallPanelShell::kWidth);
    assert(lightinator::ui::ShellFramebuffer::kHeight ==
        lightinator::ui::WallPanelShell::kHeight);
}

void shellFrameRejectsInternalOrNonDriverStorage()
{
    uint16_t framebufferBytes[lightinator::ui::ShellFramebuffer::kPixelCount] = {};
    lightinator::ui::ShellFramebuffer framebuffer;

    assert(!framebuffer.bind(
        framebufferBytes,
        sizeof(framebufferBytes),
        lightinator::ui::ShellFramebuffer::Storage::Internal));
    assert(!framebuffer.bind(
        framebufferBytes,
        sizeof(framebufferBytes),
        lightinator::ui::ShellFramebuffer::Storage::ExternalPanelOwned));
    assert(!framebuffer.isBound());
}

void shellFrameRejectsTruncatedDriverStorage()
{
    uint16_t driverFramebuffer[lightinator::ui::ShellFramebuffer::kPixelCount] = {};
    lightinator::ui::ShellFramebuffer framebuffer;

    assert(!framebuffer.bind(
        driverFramebuffer,
        lightinator::ui::ShellFramebuffer::kByteCount - 2,
        lightinator::ui::ShellFramebuffer::Storage::ExternalDriver));
    assert(!framebuffer.isBound());
}

} // namespace

int main()
{
    favoritesStartAtHome();
    originalHeaderAndDrawerGeometryIsPreserved();
    burgerOpensAndClosesTheOriginalDrawer();
    lightsAreReachableFromTheBurgerMenu();
    aDragThroughTheMenuDoesNotNavigate();
    tappingOutsideTheDrawerDismissesIt();
    renderPassesContinueUntilComplete();
    stalledRenderingIsReportedAsFailure();
    wakingTouchIsConsumedUntilRelease();
    fullScreenShellFrameUsesOnlyDriverBackedExternalStorage();
    shellFrameRejectsInternalOrNonDriverStorage();
    shellFrameRejectsTruncatedDriverStorage();
    return 0;
}
