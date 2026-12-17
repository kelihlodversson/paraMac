#include "ptos.h"

#include <quickdraw/windowRaster.h>
#include <wind/windFrontend.h>

#include <algorithm>

namespace Executor
{

bool PtosVideoDriver::setMode(int width, int height, int bpp, bool grayscale)
{
    if(!windows_)
    {
        auto system = Ptos::openWindowSystem(display_);
        if(!system)
            return false;
        windows_ = std::make_shared<Ptos::RetainedWindows>(std::move(system), readWindowFrontendPixels);
        enableWindowRasters(true);
        setWindowFrontend(windows_);
    }

    // Keep a guest screen bitmap for the Window Manager's coordinate system.
    // CDIS reads the converted contents of the independent window rasters.
    if(!width)
        width = this->width() ? this->width() : std::min(display_.right, 4095);
    if(!height)
        height = this->height() ? this->height() : std::min(display_.bottom, 32766);
    if(!bpp)
        bpp = 32;
    if(width > 4095 || height > 32766 || !isAcceptableMode(width, height, bpp, grayscale))
        return false;
    framebuffer_ = Framebuffer(width, height, bpp);
    framebuffer_.grayscale = grayscale;
    return true;
}

void PtosVideoDriver::noteUpdatesDone()
{
    windows_->retry();
}

void PtosVideoDriver::endEventLoop()
{
    setWindowFrontend(nullptr);
    windows_.reset();
    enableWindowRasters(false);
}

}
