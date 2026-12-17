#include "ptos.h"
#include "input.h"

#include <quickdraw/windowRaster.h>
#include <rsys/keyboard.h>
#include <wind/windFrontend.h>

#include <algorithm>

namespace Executor
{
namespace
{

constexpr uint32_t leftButton = 1;
constexpr int focusIntervalMs = 10;

struct Modifier
{
    uint32_t bits;
    uint8_t mac;
};

// CUIS reports Atari Kbshift levels. The Atari Alt key serves as Command.
constexpr Modifier modifierKeys[] = {{3, MKV_LEFTSHIFT}, {4, MKV_LEFTCNTL}, {8, MKV_CLOVER}};

uint8_t macKey(uint32_t key)
{
    const auto scan = (key >> 16) & 0xff;
    switch(scan)
    {
        case 0x1d: case 0x2a: case 0x36: case 0x38:
            return 0xff; // Modifier levels are delivered separately.
        case 0x47: case 0x77: return MKV_HOME;
        case 0x48: return MKV_UPARROW;
        case 0x4b: case 0x73: return MKV_LEFTARROW;
        case 0x4d: case 0x74: return MKV_RIGHTARROW;
        case 0x50: return MKV_DOWNARROW;
        case 0x52: case 0x62: return MKV_HELP;
        case 0x53: return MKV_DELFORWARD;
        case 0x61: return MKV_ESCAPE; // Atari Undo.
        case 0x72: return MKV_NUMENTER;
        default: return scan <= 0x44 ? ibm_virt_to_mac_virt[scan] : 0xff;
    }
}

}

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
    if(windows_)
        windows_->retry();
}

void PtosVideoDriver::pollInput(bool allowActivation)
{
    pumpInput(0, allowActivation);
}

bool PtosVideoDriver::waitForInput()
{
    if(!windows_ || pumping_)
        return false;
    pumpInput(focusIntervalMs, false);
    return true;
}

void PtosVideoDriver::releaseButton()
{
    if(capture_)
    {
        capture_ = 0;
        callbacks_->mouseButtonEvent(false);
    }
}

void PtosVideoDriver::updateModifiers(uint32_t modifiers)
{
    for(const auto& [bits, key] : modifierKeys)
        if(bool(modifiers_ & bits) != bool(modifiers & bits))
            callbacks_->keyboardEvent((modifiers & bits) != 0, key);
    modifiers_ = modifiers;
}

void PtosVideoDriver::pumpInput(int milliseconds, bool allowActivation)
{
    if(!windows_ || pumping_)
        return;
    // Guest callbacks may enter Toolbox traps again. The outer frame owns
    // the committed sample and any activation it has taken from CUIS.
    struct PumpScope
    {
        bool& active;
        explicit PumpScope(bool& active) : active(active) { active = true; }
        ~PumpScope() { active = false; }
    } scope(pumping_);

    auto& input = *windows_->input();
    const auto sample = input.poll(milliseconds);
    const auto live = input.pointer();
    if(sample && sample->notices)
        if(const auto activation = input.takeActivation())
            requestedFocus_ = windows_->windowId(*activation);

    auto focus = windows_->focusedWindow();
    if(allowActivation && windowFrontendCanActivate() && !capture_)
    {
        const auto modal = modalWindowFrontendId();
        if(requestedFocus_)
        {
            const auto target = modal ? modal : requestedFocus_;
            if(!windows_->visible(target) || windows_->activate(target))
            {
                requestedFocus_ = 0;
                focus = windows_->focusedWindow();
            }
        }
        if(focus && (!modal || focus == modal))
            if(auto window = windowForFrontendId(focus); window && window != FrontWindow())
                SelectWindow(window);
    }

    if(!focus || (capture_ && !windows_->visible(capture_)))
        releaseButton();
    if(bool(focus) != bool(focused_))
    {
        if(focus)
            callbacks_->resumeEvent(false);
        else
        {
            updateModifiers(0);
            callbacks_->suspendEvent();
        }
    }
    focused_ = focus;

    const auto wheel = input.takeWheel();
    if(!live && !sample)
        return;
    const auto pointer = sample && sample->buttonChanged ? sample->pointer
                         : live ? *live : sample->pointer;
    const auto hit = windows_->windowId(input.windowAt(pointer.x, pointer.y));
    if((hit || capture_) && (mouseX_ != pointer.x || mouseY_ != pointer.y))
    {
        mouseX_ = pointer.x;
        mouseY_ = pointer.y;
        callbacks_->mouseMoved(mouseX_, mouseY_);
    }
    if(focus)
        updateModifiers(pointer.modifiers);
    if(wheel && focus && (hit || capture_))
        callbacks_->mouseWheelEvent(0, wheel, pointer.x, pointer.y);
    if(sample && sample->buttonChanged)
    {
        if(!(pointer.buttons & leftButton))
            releaseButton();
        else if(!capture_ && hit && focus)
        {
            capture_ = hit;
            callbacks_->mouseButtonEvent(true);
        }
    }
    if(focus && sample && sample->key)
    {
        // The BIOS queue contains make/repeat records with the modifier
        // snapshot that applied at the key. It has no matching break record.
        const auto key = macKey(*sample->key);
        if(key != 0xff)
        {
            updateModifiers((*sample->key >> 24) & 15);
            callbacks_->keyboardEvent(true, key);
            callbacks_->keyboardEvent(false, key);
            updateModifiers(pointer.modifiers);
        }
    }
}

void PtosVideoDriver::setCursor(char* data, uint16_t mask[16], int x, int y)
{
    if(windows_ && data && mask)
        windows_->input()->cursor(data, mask, x, y);
}

void PtosVideoDriver::setCursorVisible(bool show)
{
    if(windows_ && show != cursorVisible_)
    {
        windows_->input()->showCursor(show);
        cursorVisible_ = show;
    }
}

void PtosVideoDriver::endEventLoop()
{
    releaseButton();
    if(focused_)
        callbacks_->suspendEvent();
    setWindowFrontend(nullptr);
    windows_.reset();
    enableWindowRasters(false);
}

}
