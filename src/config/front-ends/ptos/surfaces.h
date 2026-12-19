#pragma once

#include <vdriver/windowfrontend.h>

#include <functional>
#include <map>
#include <optional>

namespace Executor::Ptos
{

class InputSource;
using ReadScreen = std::function<void(WindowRect, std::vector<uint32_t>&)>;

struct NativeWindow
{
    int32_t handle;
    uint32_t publicId;
};

struct SurfaceLayout
{
    int width, height, stride;
};

class Mapping
{
public:
    Mapping(SurfaceLayout layout, uint8_t* pixels) : layout(layout), pixels(pixels) {}
    virtual ~Mapping() = default;

    const SurfaceLayout layout;
    uint8_t* const pixels;
};

class WindowSystem
{
public:
    virtual ~WindowSystem() = default;
    virtual std::unique_ptr<Mapping> allocate(SurfaceLayout layout) = 0;
    virtual std::optional<NativeWindow> create(WindowRect bounds) = 0;
    virtual bool configure(int32_t handle, WindowRect bounds) = 0;
    virtual bool bind(int32_t handle, const Mapping& mapping) = 0;
    virtual bool show(int32_t handle) = 0;
    virtual bool hide(int32_t handle) = 0;
    virtual bool destroy(int32_t handle) = 0;
    virtual bool raise(int32_t handle, bool activateAcrossSessions) = 0;
    virtual uint32_t frontWindow() = 0;
    virtual void trackingOutline(const WindowSurface*) {}
    virtual void presentMenus(const WindowFrame&, bool) {}
    virtual InputSource* input() { return nullptr; }
    virtual bool focused(int32_t) { return false; }
    virtual bool lockDisplay() = 0;
    virtual void unlockDisplay() = 0;
};

std::unique_ptr<WindowSystem> openWindowSystem(WindowRect& display, ReadScreen readScreen);

class RetainedWindows final : public WindowFrontend
{
public:
    using ReadPixels = std::function<void(WindowId, WindowRect, std::vector<uint32_t>&)>;

    RetainedWindows(std::unique_ptr<WindowSystem> system, ReadPixels readPixels);
    ~RetainedWindows() override;

    bool present(std::shared_ptr<const WindowFrame> frame) override;
    bool retainsTrackingOutline() const override { return true; }
    bool retainsMenus() const override { return true; }
    void retry();
    void retryMenus();
    InputSource* input() { return system_->input(); }
    WindowId windowId(uint32_t publicId) const;
    WindowId focusedWindow() const;
    bool visible(WindowId id) const;
    bool activate(WindowId id);

private:
    struct Window
    {
        std::optional<NativeWindow> native;
        std::unique_ptr<Mapping> backing;
        WindowRect bounds = {};
        bool visible = false;
    };

    void update();
    bool synchronize(const WindowSurface& surface, Window& window, const WindowRegion& damage);
    bool replace(Window& window, std::unique_ptr<Mapping> backing, WindowRect bounds);
    void paint(const WindowSurface& surface, Mapping& backing, WindowRect bounds,
               const WindowRegion& damage);

    std::unique_ptr<WindowSystem> system_;
    ReadPixels readPixels_;
    std::map<WindowId, Window> windows_;
    std::shared_ptr<const WindowFrame> frame_;
    std::vector<uint32_t> pixels_;
    WindowId front_ = 0;
    bool pending_ = false;
    bool outlineVisible_ = false;
};

}
