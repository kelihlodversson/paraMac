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
    enum Kind { drawing, layout };
    explicit WindowUpdateScope(Kind kind = drawing) noexcept;
    ~WindowUpdateScope();

    WindowUpdateScope(const WindowUpdateScope&) = delete;
    WindowUpdateScope& operator=(const WindowUpdateScope&) = delete;

private:
    bool observing_;
    bool layout_;
};

class ModalWindowScope
{
public:
    explicit ModalWindowScope(WindowPtr window) noexcept;
    ~ModalWindowScope();

    ModalWindowScope(const ModalWindowScope&) = delete;
    ModalWindowScope& operator=(const ModalWindowScope&) = delete;

private:
    WindowPtr previous_;
};

void resetWindowFrontend(bool windowManagerReady = false) noexcept;
void windowFrontendCreated(WindowPeek window, INTEGER procId) noexcept;
void windowFrontendClosed(WindowPtr window) noexcept;
void windowFrontendDamage(WindowRect rect) noexcept;
void flushWindowFrontend() noexcept;
void flushWindowFrontendScreenDamage() noexcept;
bool windowFrontendCanReadScreen() noexcept;
WindowPtr windowForFrontendId(WindowId id) noexcept;
WindowId modalWindowFrontendId() noexcept;
bool windowFrontendCanActivate() noexcept;
void readWindowFrontendPixels(WindowId id, WindowRect rect, std::vector<uint32_t>& pixels);
void windowFrontendDrawnMenuBar() noexcept;
void windowFrontendOpenMenu(Rect bounds) noexcept;
void windowFrontendCloseMenu() noexcept;
void windowFrontendDragOutline(RgnHandle outline) noexcept;
bool windowFrontendRetainsTrackingOutline() noexcept;
bool windowFrontendGrowOutline(Rect bounds) noexcept;

}
