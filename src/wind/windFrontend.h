#pragma once

#include <WindowMgr.h>
#include <vdriver/windowfrontend.h>

namespace Executor
{

// A Toolbox operation may call other Window Manager traps from its WDEF.
// Publish only after the outer operation has restored consistent state.
class WindowUpdateScope
{
public:
    WindowUpdateScope() noexcept;
    ~WindowUpdateScope();

    WindowUpdateScope(const WindowUpdateScope&) = delete;
    WindowUpdateScope& operator=(const WindowUpdateScope&) = delete;

private:
    bool observing_;
};

void resetWindowFrontend(bool windowManagerReady = false) noexcept;
void windowFrontendCreated(WindowPeek window, INTEGER procId) noexcept;
void windowFrontendClosed(WindowPtr window) noexcept;
void windowFrontendDamage(WindowRect rect) noexcept;
void flushWindowFrontend() noexcept;
void readWindowFrontendPixels(WindowId id, WindowRect rect, std::vector<uint32_t>& pixels);
void windowFrontendOpenMenu(Rect bounds) noexcept;
void windowFrontendCloseMenu() noexcept;
void windowFrontendDragOutline(RgnHandle outline) noexcept;

}
