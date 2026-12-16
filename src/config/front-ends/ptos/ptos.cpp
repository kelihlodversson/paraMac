#include "ptos.h"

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
        windows_ = std::make_shared<Ptos::RetainedWindows>(std::move(system),
            [this](WindowRect rect, std::vector<uint32_t>& pixels) {
                captureARGB(Rect{int16_t(rect.top), int16_t(rect.left),
                                 int16_t(rect.bottom), int16_t(rect.right)}, pixels);
            });
        setWindowFrontend(windows_);
    }

    // QuickDraw still uses screen coordinates and a guest-only pixel store.
    // The host display is driven exclusively by the per-window mappings.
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
    windows_->setScreen({0, 0, height, width});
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
}

}
