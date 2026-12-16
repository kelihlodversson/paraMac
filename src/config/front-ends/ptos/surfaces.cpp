#include "surfaces.h"

#include <algorithm>
#include <cstring>

namespace Executor::Ptos
{
namespace
{

bool valid(WindowRect rect)
{
    return rect.top < rect.bottom && rect.left < rect.right;
}

bool isWindow(WindowRole role)
{
    return role == WindowRole::application || role == WindowRole::dialog || role == WindowRole::palette;
}

WindowRect intersection(WindowRect a, WindowRect b)
{
    return {std::max(a.top, b.top), std::max(a.left, b.left),
            std::min(a.bottom, b.bottom), std::min(a.right, b.right)};
}

WindowRect enclosing(const WindowRegion& shape)
{
    if(shape.empty())
        return {};
    WindowRect bounds = shape.front();
    for(auto rect : shape)
        bounds = {std::min(bounds.top, rect.top), std::min(bounds.left, rect.left),
                  std::max(bounds.bottom, rect.bottom), std::max(bounds.right, rect.right)};
    return bounds;
}

WindowRegion subtract(WindowRegion region, const WindowRegion& occluders)
{
    for(auto above : occluders)
    {
        WindowRegion remainder;
        for(auto rect : region)
        {
            const auto overlap = intersection(rect, above);
            if(!valid(overlap))
            {
                remainder.push_back(rect);
                continue;
            }
            for(auto part : {WindowRect{rect.top, rect.left, overlap.top, rect.right},
                             WindowRect{overlap.bottom, rect.left, rect.bottom, rect.right},
                             WindowRect{overlap.top, rect.left, overlap.bottom, overlap.left},
                             WindowRect{overlap.top, overlap.right, overlap.bottom, rect.right}})
                if(valid(part))
                    remainder.push_back(part);
        }
        region = std::move(remainder);
    }
    return region;
}

std::optional<SurfaceLayout> layoutFor(WindowRect bounds)
{
    const auto width = int64_t(bounds.right) - bounds.left;
    const auto height = int64_t(bounds.bottom) - bounds.top;
    const auto stride = (width * 4 + 63) & ~int64_t(63);
    if(width <= 0 || height <= 0 || stride > INT32_MAX || height > INT32_MAX / stride)
        return std::nullopt;
    return SurfaceLayout{int(width), int(height), int(stride)};
}

class DisplayUpdate
{
public:
    explicit DisplayUpdate(WindowSystem& system) : system_(system), locked_(system.lockDisplay()) {}
    ~DisplayUpdate() { if(locked_) system_.unlockDisplay(); }
    explicit operator bool() const { return locked_; }

private:
    WindowSystem& system_;
    bool locked_;
};

}

RetainedWindows::RetainedWindows(std::unique_ptr<WindowSystem> system, ReadPixels readPixels)
    : system_(std::move(system)), readPixels_(std::move(readPixels))
{}

RetainedWindows::~RetainedWindows()
{
    for(const auto& [id, window] : windows_)
        if(window.native)
            system_->destroy(window.native->handle);
}

void RetainedWindows::setScreen(WindowRect screen)
{
    screen_ = screen;
    pending_ = bool(frame_);
}

bool RetainedWindows::present(std::shared_ptr<const WindowFrame> frame)
{
    frame_ = std::move(frame);
    try
    {
        update();
    }
    catch(const std::bad_alloc&)
    {
        pending_ = true;
    }
    return true;
}

void RetainedWindows::retry()
{
    if(pending_ && frame_)
        present(frame_);
}

void RetainedWindows::update()
{
    const bool fullRefresh = pending_;
    pending_ = false;
    const auto& surfaces = frame_->surfaces;
    for(auto it = windows_.begin(); it != windows_.end();)
    {
        const auto surface = std::ranges::find(surfaces, it->first, &WindowSurface::id);
        auto& window = it->second;
        if(surface == surfaces.end())
        {
            if(!window.native || system_->destroy(window.native->handle))
            {
                it = windows_.erase(it);
                continue;
            }
            pending_ = true;
        }
        else if(window.visible && (!surface->visible || surface->structure.empty()))
        {
            if(system_->hide(window.native->handle))
                window.visible = false;
            else
                pending_ = true;
        }
        ++it;
    }

    struct PaintWindow
    {
        const WindowSurface& surface;
        WindowRegion visible;
    };
    std::vector<PaintWindow> work;
    WindowRegion covering;
    for(const auto& surface : surfaces)
    {
        if(!surface.visible)
            continue;
        if(isWindow(surface.role) && !surface.structure.empty())
            work.push_back({surface, subtract(surface.structure, covering)});
        covering.insert(covering.end(), surface.structure.begin(), surface.structure.end());
    }
    for(auto it = work.rbegin(); it != work.rend(); ++it)
    {
        const auto& [surface, visible] = *it;
        auto& window = windows_[surface.id];
        const auto damage = std::ranges::find(frame_->damage, surface.id, &WindowDamage::id);
        const WindowRegion empty;
        const auto& dirty = fullRefresh ? visible : (damage != frame_->damage.end() ? damage->region : empty);
        if(!synchronize(surface, window, visible, dirty))
            pending_ = true;
    }

    // SHOW places new windows at the front. For an existing window, raise it
    // only when our previous front still owns the global front position.
    const WindowId newFront = work.empty() ? 0 : work.front().surface.id;
    if(newFront && front_ && newFront != front_)
    {
        const auto previous = windows_.find(front_);
        const auto& current = windows_.at(newFront);
        if(previous != windows_.end() && previous->second.visible && current.visible &&
           system_->frontWindow() == previous->second.native->publicId &&
           !system_->raise(current.native->handle))
        {
            pending_ = true;
            return;
        }
    }
    front_ = newFront;
}

bool RetainedWindows::synchronize(const WindowSurface& surface, Window& window,
                                  const WindowRegion& visible, const WindowRegion& damage)
{
    const auto bounds = enclosing(surface.structure);
    const auto layout = layoutFor(bounds);
    if(!layout)
        return false;
    const bool resize = !window.backing || window.backing->layout.width != layout->width ||
                        window.backing->layout.height != layout->height;
    if(resize)
    {
        auto backing = system_->allocate(*layout);
        if(!backing)
            return false;
        if(window.backing)
        {
            const auto& old = *window.backing;
            const auto bytes = 4 * std::min(layout->width, old.layout.width);
            const auto rows = std::min(layout->height, old.layout.height);
            for(int y = 0; y < rows; ++y)
                std::memcpy(backing->pixels + size_t(y) * layout->stride,
                            old.pixels + size_t(y) * old.layout.stride, bytes);
        }
        paint(*backing, bounds, visible, visible);
        if(!replace(window, std::move(backing), bounds))
            return false;
    }
    else
    {
        const bool moved = bounds != window.bounds;
        if(moved && !system_->configure(window.native->handle, bounds))
            return false;
        window.bounds = bounds;
        paint(*window.backing, bounds, visible, moved || !window.visible ? visible : damage);
    }
    if(!window.visible)
    {
        if(!system_->show(window.native->handle))
            return false;
        window.visible = true;
    }
    return true;
}

bool RetainedWindows::replace(Window& window, std::unique_ptr<Mapping> backing, WindowRect bounds)
{
    if(!window.native)
    {
        const auto native = system_->create(bounds);
        if(!native)
            return false;
        if(!system_->bind(native->handle, *backing))
        {
            if(!system_->destroy(native->handle))
                window.native = native;
            return false;
        }
        window.native = native;
    }
    else
    {
        DisplayUpdate update(*system_);
        const auto handle = window.native->handle;
        if(!update || !system_->bind(handle, *backing))
            return false;
        if(!system_->configure(handle, bounds))
        {
            if(window.backing && system_->bind(handle, *window.backing))
                return false;
            if(system_->destroy(handle))
                window = {};
            return false;
        }
    }
    window.backing = std::move(backing);
    window.bounds = bounds;
    return true;
}

void RetainedWindows::paint(Mapping& backing, WindowRect bounds, const WindowRegion& visible,
                            const WindowRegion& damage)
{
    const auto copy = [&](WindowRect rect) {
        rect = intersection(rect, screen_);
        if(!valid(rect))
            return;
        readPixels_(rect, pixels_);
        const auto width = rect.right - rect.left;
        const auto height = rect.bottom - rect.top;
        if(pixels_.size() != size_t(width) * height)
            return;
        for(int y = 0; y < height; ++y)
        {
            auto* destination = backing.pixels + size_t(rect.top - bounds.top + y) * backing.layout.stride
                + 4 * (rect.left - bounds.left);
            const auto* source = pixels_.data() + size_t(y) * width;
            for(int x = 0; x < width; ++x)
            {
                *destination++ = source[x];
                *destination++ = source[x] >> 8;
                *destination++ = source[x] >> 16;
                *destination++ = 0;
            }
        }
    };
    for(auto clip : visible)
    {
        if(&visible == &damage)
            copy(clip);
        else
            for(auto area : damage)
                copy(intersection(area, clip));
    }
}

}
