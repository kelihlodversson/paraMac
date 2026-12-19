#pragma once

#include <CQuickDraw.h>
#include <WindowMgr.h>
#include <vdriver/windowfrontend.h>

#include <optional>

namespace Executor
{

void enableWindowRasters(bool enabled);
bool windowRastersEnabled();
void resetWindowRasters();
void closeWindowRaster(WindowPtr window);
void updateWindowRaster(WindowPtr window);
bool hasWindowRaster(WindowPtr window);
void refreshWindowRasters();
bool importLegacyScreen();
void importLegacyScreenCopy(const PixMap& pixmap, const Rect& rect);
void projectLegacyScreen(const WindowFrame& frame, const WindowFrame* previous);

// Draw with the Window Manager port into this window's backing. Ordinary
// application and GWorld ports are resolved independently of this scope.
class WindowRasterScope
{
public:
    explicit WindowRasterScope(WindowPtr window);
    ~WindowRasterScope();

    WindowRasterScope(const WindowRasterScope&) = delete;
    WindowRasterScope& operator=(const WindowRasterScope&) = delete;

private:
    WindowPtr previous_;
};

PixMap* redirectWindowPixmap(PixMap* logical, const BitMap* original, PixMap& local);
WindowPtr windowRasterPortForBitmap(const BitMap* bitmap);
bool isWindowRaster(const PixMap* pixmap);
void prepareWindowRaster(const PixMap& pixmap, const Rect& rect);
void clipWindowRaster(RgnHandle region, const PixMap& pixmap);
void damageWindowRaster(const PixMap& pixmap, const Rect& rect);
std::optional<WindowRect> takeWindowRasterDamage(WindowPtr window);
void readWindowRaster(WindowPtr window, WindowRect rect, std::vector<uint32_t>& pixels);
std::optional<RGBColor> readWindowPortPixel(GrafPtr port, int h, int v);

}
