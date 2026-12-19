#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Executor
{

using WindowId = uint64_t;

struct WindowRect
{
    int top, left, bottom, right;
    bool operator==(const WindowRect&) const = default;
};

using WindowRegion = std::vector<WindowRect>;

enum class WindowRole
{
    application,
    dialog,
    palette,
    menuBar,
    menu,
    dragOutline
};

struct WindowSurface
{
    WindowId id;
    WindowRole role;
    bool visible = true;
    bool active = false;
    std::u32string title;
    WindowRect contentBounds = {};
    WindowRegion structure;
    WindowRegion content;
    WindowRegion update;

    bool operator==(const WindowSurface&) const = default;
};

struct WindowDamage
{
    WindowId id;
    WindowRegion region;
};

struct WindowFrame
{
    // Front to back. Hidden windows retain their place in the guest window list.
    std::vector<WindowSurface> surfaces;
    // Global guest screen coordinates, like the regions in WindowSurface.
    // These are conservative repaint hints, including for occluded surfaces.
    std::vector<WindowDamage> damage;
};

class WindowFrontend
{
public:
    virtual bool retainsTrackingOutline() const { return false; }
    virtual bool retainsMenus() const { return false; }
    virtual ~WindowFrontend() = default;

    // Called in order on the emulator thread. Queue the owned snapshot for
    // another thread if needed. Returning false detaches the frontend.
    virtual bool present(std::shared_ptr<const WindowFrame> frame) = 0;
};

// Emulator thread only, outside guest callbacks and menu or drag tracking.
// A null frontend detaches. The next frontend receives a complete scene.
void setWindowFrontend(std::shared_ptr<WindowFrontend> frontend);

}
