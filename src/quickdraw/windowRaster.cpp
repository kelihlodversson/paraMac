#include <base/common.h>
#include <quickdraw/windowRaster.h>
#include <quickdraw/cquick.h>
#include <quickdraw/rgbutil.h>
#include <wind/wind.h>
#include <wind/windFrontend.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <memory>

namespace Executor
{
namespace
{

struct DisposePixels
{
    void operator()(char* pixels) const
    {
        const auto error = LM(MemErr).get();
        DisposePtr(pixels);
        LM(MemErr) = error;
    }
};

struct Raster
{
    std::unique_ptr<char, DisposePixels> data;
    WindowRect bounds = {};     // Relative to the window's content origin.
    int stride = 0;
    int depth = 0;
    std::array<RGBColor, 256> colours{};
    std::optional<WindowRect> dirty;
};

std::map<WindowPtr, Raster> rasters;
bool enabled = false;
WindowPtr managerWindow = nullptr;

bool valid(WindowRect r)
{
    return r.left < r.right && r.top < r.bottom;
}

WindowRect intersect(WindowRect a, WindowRect b)
{
    return {std::max(a.top, b.top), std::max(a.left, b.left),
            std::min(a.bottom, b.bottom), std::min(a.right, b.right)};
}

WindowRect offset(WindowRect r, int h, int v)
{
    return {r.top + v, r.left + h, r.bottom + v, r.right + h};
}

WindowRect rectOf(const Rect& r)
{
    return {r.top, r.left, r.bottom, r.right};
}

WindowRect screenBounds(WindowPtr w, const Raster& raster)
{
    return offset(raster.bounds, PORT_RECT(w).left - PORT_BOUNDS(w).left,
                  PORT_RECT(w).top - PORT_BOUNDS(w).top);
}

const rgb_spec_t& directFormat(int depth)
{
    return depth == 16 ? mac_16bpp_rgb_spec : mac_32bpp_rgb_spec;
}

uint32_t readPixel(const Raster& raster, int x, int y)
{
    const auto* row = reinterpret_cast<const uint8_t*>(raster.data.get())
        + size_t(y - raster.bounds.top) * raster.stride;
    const int bit = (x - raster.bounds.left) * raster.depth;
    if(raster.depth <= 8)
        return (row[bit / 8] >> (8 - raster.depth - bit % 8)) & ((1u << raster.depth) - 1);
    if(raster.depth == 16)
    {
        uint16_t pixel;
        std::memcpy(&pixel, row + bit / 8, sizeof(pixel));
        return pixel;
    }
    uint32_t pixel;
    std::memcpy(&pixel, row + bit / 8, sizeof(pixel));
    return pixel;
}

void writePixel(Raster& raster, int x, int y, uint32_t pixel)
{
    auto* row = reinterpret_cast<uint8_t*>(raster.data.get())
        + size_t(y - raster.bounds.top) * raster.stride;
    const int bit = (x - raster.bounds.left) * raster.depth;
    if(raster.depth <= 8)
    {
        const int shift = 8 - raster.depth - bit % 8;
        const auto mask = ((1u << raster.depth) - 1) << shift;
        row[bit / 8] = (row[bit / 8] & ~mask) | ((pixel << shift) & mask);
    }
    else if(raster.depth == 16)
    {
        const auto word = uint16_t(pixel);
        std::memcpy(row + bit / 8, &word, sizeof(word));
    }
    else
        std::memcpy(row + bit / 8, &pixel, sizeof(pixel));
}

RGBColor decode(const Raster& raster, int x, int y)
{
    const auto pixel = readPixel(raster, x, y);
    if(raster.depth <= 8)
        return raster.colours[pixel];
    const auto& format = directFormat(raster.depth);
    RGBColor colour;
    format.pixel_to_rgbcolor(&format, pixel, &colour);
    return colour;
}

uint32_t encode(const Raster& raster, RGBColor colour)
{
    if(raster.depth <= 8)
        return ROMlib_search_proc(&colour);
    const auto& format = directFormat(raster.depth);
    return format.rgbcolor_to_pixel(&format, &colour, true);
}

void updateColours(Raster& raster)
{
    if(raster.depth <= 8)
    {
        const CTabHandle table = PIXMAP_TABLE(GD_PMAP(LM(MainDevice)));
        const int n = std::min<int>(CTAB_SIZE(table) + 1, 1 << raster.depth);
        const ColorSpec* entries = CTAB_TABLE(table);
        for(int i = 0; i < n; ++i)
            raster.colours[i] = entries[i].rgb;
    }
}

auto rasterForPixels(const PixMap& map)
{
    return std::ranges::find_if(rasters, [&](const auto& entry) {
        return entry.second.data && map.baseAddr == entry.second.data.get();
    });
}

bool matchesPort(GrafPtr port, const BitMap* original, const PixMap* logical = nullptr)
{
    if(!port)
        return false;
    if(original == PORT_BITS_FOR_COPY(port))
        return true;
    if(!CGrafPort_p(port))
        return false;
    const auto* pixmap = (*CPORT_PIXMAP(port)).get();
    return pixmap && (logical == pixmap || original == reinterpret_cast<const BitMap*>(pixmap));
}

}

void enableWindowRasters(bool on)
{
    enabled = on;
    if(!on)
        resetWindowRasters();
}

bool windowRastersEnabled()
{
    return enabled;
}

void resetWindowRasters()
{
    rasters.clear();
}

void closeWindowRaster(WindowPtr window)
{
    rasters.erase(window);
}

bool hasWindowRaster(WindowPtr window)
{
    const auto it = rasters.find(window);
    return it != rasters.end() && bool(it->second.data);
}

void updateWindowRaster(WindowPtr window)
{
    if(!enabled || !window || !WINDOW_STRUCT_REGION(window))
        return;
    const auto bounds = offset(rectOf((*WINDOW_STRUCT_REGION(window))->rgnBBox),
                               PORT_BOUNDS(window).left - PORT_RECT(window).left,
                               PORT_BOUNDS(window).top - PORT_RECT(window).top);
    if(!valid(bounds))
        return;
    auto& old = rasters[window];
    const int depth = PIXMAP_PIXEL_SIZE(GD_PMAP(LM(MainDevice)));
    if(old.data && old.bounds == bounds && old.depth == depth)
        return;

    Raster next;
    next.depth = depth;
    next.bounds = bounds;
    next.stride = ((int64_t(bounds.right - bounds.left) * depth + 31) / 32) * 4;
    const auto bytes = int64_t(next.stride) * (bounds.bottom - bounds.top) + 4;
    if(next.stride >= 0x4000 || bytes > INT32_MAX - 64)
        return;
    {
        const auto error = LM(MemErr).get();
        TheZoneGuard zone(LM(ApplZone));
        next.data.reset(NewPtrClear(Size(bytes)));
        LM(MemErr) = error;
    }
    if(!next.data)
        return;

    TheGDeviceGuard device(LM(MainDevice));
    if(depth <= 8)
    {
        const auto gd = LM(MainDevice).get();
        const auto ctab = PIXMAP_TABLE(GD_PMAP(gd));
        if(CTAB_SEED(ctab) != ITAB_SEED(GD_ITABLE(gd)))
            MakeITable(ctab, GD_ITABLE(gd), GD_RES_PREF(gd));
    }
    updateColours(next);
    const RGBColor background = validate_colors_for_window(window)[wContentColor];
    const auto fill = encode(next, background);
    const auto overlap = old.data ? intersect(bounds, old.bounds) : WindowRect{};
    for(int y = bounds.top; y < bounds.bottom; ++y)
        for(int x = bounds.left; x < bounds.right; ++x)
        {
            uint32_t pixel = fill;
            if(x >= overlap.left && x < overlap.right && y >= overlap.top && y < overlap.bottom)
                pixel = old.depth == depth ? readPixel(old, x, y) : encode(next, decode(old, x, y));
            writePixel(next, x, y, pixel);
        }
    next.dirty = bounds;
    old = std::move(next);
}

void refreshWindowRasters()
{
    if(!enabled)
        return;
    for(auto& [window, raster] : rasters)
    {
        updateWindowRaster(window);
        if(raster.data)
        {
            if(raster.depth == PIXMAP_PIXEL_SIZE(GD_PMAP(LM(MainDevice))))
                updateColours(raster);
            raster.dirty = raster.bounds;
        }
    }
    flushWindowFrontend();
}

WindowRasterScope::WindowRasterScope(WindowPtr window) : previous_(managerWindow)
{
    if(enabled)
        managerWindow = window;
}

WindowRasterScope::~WindowRasterScope()
{
    managerWindow = previous_;
}

PixMap* redirectWindowPixmap(PixMap* logical, const BitMap* original, PixMap& local)
{
    if(!enabled || rasters.empty() || !active_screen_addr_p(logical))
        return logical;
    auto it = rasters.end();
    const auto port = qdGlobals().thePort.get();
    if(!original || matchesPort(port, original, logical))
        it = rasters.find((port == wmgr_port || port == LM(WMgrPort)) ? managerWindow : port);
    if(it == rasters.end() && original)
        it = std::ranges::find_if(rasters, [&](const auto& entry) {
            return matchesPort(entry.first, original, logical);
        });
    if(it == rasters.end() || !it->second.data)
        return logical;

    const auto& [window, raster] = *it;
    const auto bounds = offset(screenBounds(window, raster), logical->bounds.left, logical->bounds.top);
    local = *logical;
    local.baseAddr = raster.data.get();
    local.rowBytes = raster.stride | PIXMAP_DEFAULT_ROW_BYTES;
    local.pmTable = PIXMAP_TABLE(GD_PMAP(LM(MainDevice)));
    local.bounds = Rect{int16_t(bounds.top), int16_t(bounds.left),
                        int16_t(bounds.bottom), int16_t(bounds.right)};
    pixmap_set_pixel_fields(&local, raster.depth);
    return &local;
}

WindowPtr windowRasterPortForBitmap(const BitMap* bitmap)
{
    if(!enabled)
        return nullptr;
    const auto it = std::ranges::find_if(rasters, [&](const auto& entry) {
        return matchesPort(entry.first, bitmap);
    });
    return it == rasters.end() ? nullptr : it->first;
}

bool isWindowRaster(const PixMap* map)
{
    return enabled && rasterForPixels(*map) != rasters.end();
}

void clipWindowRaster(RgnHandle region, const PixMap& pixmap)
{
    auto clip = NewRgn();
    RectRgn(clip, &pixmap.bounds);
    SectRgn(region, clip, region);
    DisposeRgn(clip);
}

void damageWindowRaster(const PixMap& pixmap, const Rect& rect)
{
    if(!enabled)
        return;
    const auto it = rasterForPixels(pixmap);
    if(it == rasters.end())
        return;
    auto& raster = it->second;
    auto clipped = intersect(offset(rectOf(rect), raster.bounds.left - pixmap.bounds.left,
                                   raster.bounds.top - pixmap.bounds.top), raster.bounds);
    if(!valid(clipped))
        return;
    if(raster.dirty)
    {
        const auto old = *raster.dirty;
        clipped = {std::min(old.top, clipped.top), std::min(old.left, clipped.left),
                   std::max(old.bottom, clipped.bottom), std::max(old.right, clipped.right)};
    }
    raster.dirty = clipped;
    flushWindowFrontend();
}

std::optional<WindowRect> takeWindowRasterDamage(WindowPtr window)
{
    const auto it = rasters.find(window);
    if(it == rasters.end() || !it->second.dirty)
        return std::nullopt;
    auto& raster = it->second;
    const auto bounds = screenBounds(window, raster);
    const auto dirty = offset(*raster.dirty, bounds.left - raster.bounds.left, bounds.top - raster.bounds.top);
    raster.dirty.reset();
    return dirty;
}

void readWindowRaster(WindowPtr window, WindowRect rect, std::vector<uint32_t>& pixels)
{
    pixels.assign(size_t(rect.right - rect.left) * (rect.bottom - rect.top), 0);
    const auto it = rasters.find(window);
    if(it == rasters.end() || !it->second.data)
        return;
    const auto& raster = it->second;
    const auto bounds = screenBounds(window, raster);
    const auto clip = intersect(rect, bounds);
    for(int y = clip.top; y < clip.bottom; ++y)
        for(int x = clip.left; x < clip.right; ++x)
        {
            const auto c = decode(raster, x - bounds.left + raster.bounds.left,
                                  y - bounds.top + raster.bounds.top);
            pixels[size_t(y - rect.top) * (rect.right - rect.left) + x - rect.left]
                = 0xff000000u | (uint32_t(c.red) >> 8) << 16 | (uint32_t(c.green) >> 8) << 8
                  | (uint32_t(c.blue) >> 8);
        }
}

std::optional<RGBColor> readWindowPortPixel(GrafPtr port, int h, int v)
{
    if(!enabled || PORT_BASEADDR(port) != PIXMAP_BASEADDR(GD_PMAP(LM(MainDevice))))
        return std::nullopt;
    const auto w = port == wmgr_port || port == LM(WMgrPort) ? managerWindow : port;
    const auto it = rasters.find(w);
    if(it == rasters.end() || !it->second.data)
        return std::nullopt;
    const auto& raster = it->second;
    const auto bounds = offset(screenBounds(w, raster), PORT_BOUNDS(port).left, PORT_BOUNDS(port).top);
    if(h < bounds.left || h >= bounds.right || v < bounds.top || v >= bounds.bottom)
        return RGBColor{};
    return decode(raster, h - bounds.left + raster.bounds.left, v - bounds.top + raster.bounds.top);
}

}
