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
    lightsAreReachableByACompleteTap();
    aDragThroughATabDoesNotNavigate();
    renderPassesContinueUntilComplete();
    stalledRenderingIsReportedAsFailure();
    wakingTouchIsConsumedUntilRelease();
    fullScreenShellFrameUsesOnlyDriverBackedExternalStorage();
    shellFrameRejectsInternalOrNonDriverStorage();
    shellFrameRejectsTruncatedDriverStorage();
    return 0;
}
